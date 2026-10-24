#include "guance_diagnostics.h"
#include "diagnostics_json.h"
#include <array>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace {
using namespace guance::diagnostics;
int64_t now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
struct SessionEntry { std::string id; uint64_t bytes; int64_t started; };
class Collector {
public:
    explicit Collector(const guance_diagnostics_config& config)
        : config_(config), root_(fs::absolute(fs::u8path(config.directory)).lexically_normal()) {
        config_.directory = nullptr;
        if (root_ == root_.root_path() || !safe_path(root_)) throw std::invalid_argument("unsafe directory");
        fs::create_directories(root_);
        lock_ = std::make_unique<DirectoryLock>(root_ / "diagnostics.lock");
        if (!lock_->valid()) throw std::logic_error("directory already owned");
        recover();
        cleanup_locked(false);
    }
    ~Collector() { stop(); }
    int start() {
        std::lock_guard guard(mutex_);
        if (token_ != 0 || writer_.joinable()) return GUANCE_DIAGNOSTICS_BUSY;
        if (!cleanup_locked(true)) return GUANCE_DIAGNOSTICS_QUOTA;
        const auto id = "session-" + std::to_string(now_ms()) + "-" + guance::rum::cache_owner_id();
        const auto path = root_ / id;
        if (!fs::create_directory(path)) return GUANCE_DIAGNOSTICS_IO_ERROR;
        uint64_t token = 0;
        if (!guance_diagnostics_bridge_start(config_.detail_queue_capacity, &token)) { fs::remove(path); return GUANCE_DIAGNOSTICS_BUSY; }
        id_ = id; token_ = token;
        details_bytes_ = 0; details_written_ = 0; details_omitted_ = 0; session_io_errors_ = 0;
        stop_requested_ = false; details_failed_ = false; snapshot_ = {};
        snapshot_.struct_size = sizeof(snapshot_); snapshot_.version = GUANCE_DIAGNOSTICS_BRIDGE_VERSION;
        try {
            std::ofstream events(path / "events.jsonl", std::ios::binary);
            if (!events) throw std::runtime_error("details create failed");
            if (!guance_diagnostics_bridge_snapshot_get(token_, &snapshot_)) throw std::runtime_error("incompatible diagnostics bridge");
            checkpoint();
            writer_ = std::thread([this] { run(); });
        } catch (...) {
            record_io_error();
            guance_diagnostics_bridge_stop(token_);
            guance_diagnostics_bridge_snapshot_get(token_, &snapshot_);
            guance_diagnostics_bridge_release(token_); token_ = 0;
            try { checkpoint(); } catch (...) {}
            return GUANCE_DIAGNOSTICS_IO_ERROR;
        }
        return GUANCE_DIAGNOSTICS_OK;
    }
    int stop() noexcept {
        try {
            std::unique_lock guard(mutex_);
            if (joining_) return GUANCE_DIAGNOSTICS_BUSY;
            if (!writer_.joinable()) return GUANCE_DIAGNOSTICS_OK;
            joining_ = true;
            guance_diagnostics_bridge_stop(token_);
            stop_requested_ = true;
            wake_.notify_all();
            guard.unlock(); writer_.join(); guard.lock();
            guance_diagnostics_bridge_release(token_); token_ = 0; joining_ = false;
            return session_io_errors_ ? GUANCE_DIAGNOSTICS_IO_ERROR : GUANCE_DIAGNOSTICS_OK;
        } catch (...) { return GUANCE_DIAGNOSTICS_IO_ERROR; }
    }
    int set_phase(uint32_t phase) {
        std::lock_guard guard(mutex_);
        return token_ && guance_diagnostics_bridge_set_phase(token_, phase) ? GUANCE_DIAGNOSTICS_OK : GUANCE_DIAGNOSTICS_INVALID;
    }
    std::string status() {
        std::lock_guard guard(mutex_); refresh();
        return "{\"schema_version\":1,\"collecting\":" + std::string(token_ && !snapshot_.stopped ? "true" : "false") +
            ",\"session_id\":" + (id_.empty() ? "null" : json_quote(id_)) + ",\"io_errors\":" + std::to_string(io_errors_) +
            ",\"detail_records_omitted\":" + std::to_string(details_omitted_ + snapshot_.queue_omitted) +
            ",\"in_flight_uploads\":" + std::to_string(snapshot_.unfinished) + "}";
    }
    std::string sessions() {
        std::lock_guard guard(mutex_);
        std::string output = "["; bool first = true;
        for (const auto& entry : entries()) {
            if (!first) output += ','; first = false;
            const auto summary = summary_locked(entry.id);
            output += "{\"session_id\":" + json_quote(entry.id) + ",\"state\":" + checkpoint_state(summary) + ",\"bytes\":" + std::to_string(entry.bytes) + "}";
        }
        return output + "]";
    }
    std::string summary(const std::string& id) { std::lock_guard guard(mutex_); return summary_locked(id); }
    std::string records(const std::string& id, uint64_t offset, uint32_t limit) {
        std::lock_guard guard(mutex_);
        const auto path = session_path(id) / "events.jsonl";
        if (reparse(path)) throw std::runtime_error("unsafe details");
        std::ifstream input(path, std::ios::binary);
        if (!input) throw std::runtime_error("details read failed");
        std::string output = "["; std::string line; uint64_t index = 0; uint32_t count = 0;
        while (count < limit && bounded_line(input, line)) {
            if (!JsonValidator(line).valid()) { record_io_error(); continue; }
            if (index++ < offset) continue;
            if (count++) output += ',';
            output += line;
        }
        if (input.bad()) throw std::runtime_error("details read failed");
        return output + "]";
    }
    int export_session(const std::string& id, const fs::path& destination) {
        std::lock_guard guard(mutex_);
        if (token_ && id == id_) return GUANCE_DIAGNOSTICS_BUSY;
        const auto source = session_path(id);
        const auto target = fs::absolute(destination).lexically_normal();
        if (!safe_path(target) || within(target, root_) || within(root_, target) || fs::exists(target) || !fs::is_directory(target.parent_path())) return GUANCE_DIAGNOSTICS_INVALID;
        const auto summary = summary_locked(id);
        if (checkpoint_state(summary) == "\"active\"") return GUANCE_DIAGNOSTICS_BUSY;
        if (!fs::create_directory(target)) return GUANCE_DIAGNOSTICS_IO_ERROR;
        try {
            for (const auto* name : {"summary.json", "events.jsonl"}) {
                const auto file = source / name;
                if (reparse(file) || !fs::is_regular_file(file)) throw std::runtime_error("unsafe export file");
                fs::copy_file(file, target / name);
            }
        } catch (...) {
            std::error_code error;
            fs::remove(target / "summary.json", error); fs::remove(target / "events.jsonl", error); fs::remove(target, error);
            record_io_error(); return GUANCE_DIAGNOSTICS_IO_ERROR;
        }
        return GUANCE_DIAGNOSTICS_OK;
    }
    int remove_session(const std::string& id) {
        std::lock_guard guard(mutex_);
        if (token_ && id == id_) return GUANCE_DIAGNOSTICS_BUSY;
        remove_locked(id);
        if (id == id_) id_.clear();
        return GUANCE_DIAGNOSTICS_OK;
    }
    int cleanup() { std::lock_guard guard(mutex_); return cleanup_locked(false) ? GUANCE_DIAGNOSTICS_OK : GUANCE_DIAGNOSTICS_IO_ERROR; }
    void api_io_error() { std::lock_guard guard(mutex_); record_io_error(); }
private:
    guance_diagnostics_config config_;
    fs::path root_;
    std::unique_ptr<DirectoryLock> lock_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::thread writer_;
    bool stop_requested_ = false, joining_ = false, details_failed_ = false;
    std::string id_;
    uint64_t token_ = 0, details_bytes_ = 0, details_written_ = 0, details_omitted_ = 0, io_errors_ = 0, session_io_errors_ = 0;
    guance_diagnostics_bridge_snapshot snapshot_{};

    void record_io_error() { ++io_errors_; ++session_io_errors_; }
    fs::path session_path(const std::string& id) const {
        if (!session_name(id)) throw std::invalid_argument("invalid session");
        const auto path = root_ / id;
        if (reparse(path)) throw std::runtime_error("unsafe session");
        if (!fs::is_directory(path)) throw std::out_of_range("session not found");
        return path;
    }
    std::vector<SessionEntry> entries() const {
        std::vector<SessionEntry> result;
        for (const auto& entry : fs::directory_iterator(root_)) {
            const auto id = entry.path().filename().string();
            if (!session_name(id) || reparse(entry.path()) || !entry.is_directory()) continue;
            uint64_t bytes = 0;
            for (const auto& file : fs::directory_iterator(entry.path())) {
                if (reparse(file.path()) || !file.is_regular_file()) throw std::runtime_error("unsafe session entry");
                const auto size = file.file_size();
                if (UINT64_MAX - bytes < size) throw std::runtime_error("diagnostic size overflow");
                bytes += size;
            }
            int64_t started = 0;
            try { started = std::stoll(id.substr(8, id.find('-', 8) - 8)); } catch (...) {}
            result.push_back({id, bytes, started});
        }
        std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.started < b.started || (a.started == b.started && a.id < b.id); });
        return result;
    }
    void remove_locked(const std::string& id) {
        const auto path = session_path(id);
        for (const auto& entry : fs::directory_iterator(path)) {
            const auto name = entry.path().filename().string();
            if (reparse(entry.path()) || !entry.is_regular_file() || (name != "summary.json" && name != "summary.json.tmp" && name != "events.jsonl")) throw std::runtime_error("unexpected session content");
        }
        for (const auto* name : {"summary.json", "summary.json.tmp", "events.jsonl"}) fs::remove(path / name);
        if (!fs::remove(path)) throw std::runtime_error("session deletion failed");
    }
    bool cleanup_locked(bool reserve) {
        auto list = entries();
        const auto expiry = now_ms() - static_cast<int64_t>(config_.retention_days) * 86400000LL;
        for (const auto& entry : list) {
            if ((!token_ || entry.id != id_) && entry.started < expiry) remove_locked(entry.id);
        }
        list = entries(); uint64_t total = 0;
        for (const auto& entry : list) {
            if (UINT64_MAX - total < entry.bytes) throw std::runtime_error("diagnostic size overflow");
            total += entry.bytes;
        }
        const auto allowance = config_.directory_max_bytes - (reserve ? config_.session_max_bytes : 0);
        for (const auto& entry : list) {
            if (total <= allowance) break;
            if (token_ && entry.id == id_) continue;
            remove_locked(entry.id); total -= entry.bytes;
        }
        return total <= allowance;
    }
    void recover() {
        for (const auto& entry : entries()) {
            const auto path = root_ / entry.id / "summary.json";
            std::string summary;
            try { summary = read_bounded(path, summary_reserve / 2); } catch (...) {}
            const bool valid = checkpoint_valid(summary, entry.id);
            if (valid && checkpoint_state(summary) != "\"active\"") continue;
            if (valid) {
                try { summary = interrupt_checkpoint(summary); }
                catch (...) { summary.clear(); }
            }
            if (!valid || summary.empty()) {
                summary = "{\"schema_version\":1,\"platform\":\"windows\",\"implementation\":\"native\",\"session_id\":" + json_quote(entry.id) +
                    ",\"state\":\"interrupted\",\"incomplete\":true,\"recovery\":\"unreadable_checkpoint\",\"counters\":{},\"in_flight_uploads\":null}";
            }
            try {
                atomic_write(path, summary);
                const auto events = root_ / entry.id / "events.jsonl";
                if (!fs::exists(events)) { std::ofstream stream(events, std::ios::binary); if (!stream) throw std::runtime_error("recovery details failed"); }
            } catch (...) { record_io_error(); }
        }
    }
    void refresh() {
        if (token_ && !guance_diagnostics_bridge_snapshot_get(token_, &snapshot_)) throw std::runtime_error("diagnostics bridge snapshot failed");
    }
    std::string summary_locked(const std::string& id) {
        session_path(id);
        if (id == id_ && !id_.empty()) { refresh(); return make_summary(); }
        auto result = read_bounded(session_path(id) / "summary.json", summary_reserve / 2);
        if (!checkpoint_valid(result, id)) throw std::runtime_error("damaged checkpoint");
        return result;
    }
    std::string make_summary() const { return summary_json(id_, snapshot_, details_written_, details_omitted_, session_io_errors_); }
    void checkpoint() {
        const auto summary = make_summary();
        if (summary.size() > summary_reserve / 2) throw std::runtime_error("summary reserve exhausted");
        atomic_write(root_ / id_ / "summary.json", summary);
    }
    void pump() {
        std::array<guance_diagnostics_attempt, 128> events{};
        uint32_t count = 0;
        do {
            if (!guance_diagnostics_bridge_poll(token_, events.data(), static_cast<uint32_t>(events.size()), sizeof(events[0]), GUANCE_DIAGNOSTICS_BRIDGE_VERSION, &count)) throw std::runtime_error("diagnostics bridge poll failed");
            for (uint32_t i = 0; i < count; ++i) {
                ++details_omitted_; // Every dequeued record remains accounted for even if allocation fails.
                if (details_failed_) continue;
                try {
                    const auto line = event_json(id_, snapshot_.started_unix_ms, events[i]) + '\n';
                    if (line.size() > max_record_bytes || details_bytes_ + line.size() > config_.session_max_bytes - summary_reserve) continue;
                    const auto path = root_ / id_ / "events.jsonl";
                    if (reparse(path)) throw std::runtime_error("unsafe details path");
                    std::ofstream output(path, std::ios::binary | std::ios::app);
                    output.write(line.data(), static_cast<std::streamsize>(line.size())); output.flush();
                    if (!output) throw std::runtime_error("details write failed");
                    details_bytes_ += line.size(); ++details_written_; --details_omitted_;
                } catch (...) {
                    record_io_error(); details_failed_ = true;
                    /* A partial record is never followed by another record. Account
                     * its real file bytes for status/retention, never retry writes. */
                }
            }
        } while (stop_requested_ && count == events.size());
        refresh();
    }
    void run() noexcept {
        std::unique_lock guard(mutex_);
        auto checkpoint_at = std::chrono::steady_clock::now();
        for (;;) {
            try {
                pump();
                if (stop_requested_ || std::chrono::steady_clock::now() >= checkpoint_at) {
                    checkpoint(); checkpoint_at = std::chrono::steady_clock::now() + std::chrono::seconds(1);
                }
            } catch (...) { record_io_error(); }
            if (stop_requested_) return;
            wake_.wait_for(guard, std::chrono::milliseconds(100), [this] { return stop_requested_; });
        }
    }
    bool bounded_line(std::istream& stream, std::string& line) {
        line.clear(); char c = 0; bool oversized = false;
        while (stream.get(c)) {
            if (c == '\n') {
                if (oversized) { record_io_error(); line.clear(); oversized = false; continue; }
                return true;
            }
            if (line.size() < max_record_bytes) line += c; else oversized = true;
        }
        if (!line.empty() || oversized) record_io_error();
        return false;
    }
};
int copy_json(const std::string& json, char* buffer, size_t capacity, size_t* required) {
    if (!required || (!buffer && capacity != 0)) return GUANCE_DIAGNOSTICS_INVALID;
    *required = json.size() + 1;
    if (!buffer || capacity < *required) return GUANCE_DIAGNOSTICS_BUFFER_TOO_SMALL;
    std::memcpy(buffer, json.c_str(), *required); return GUANCE_DIAGNOSTICS_OK;
}
template <typename Operation> int invoke(guance_diagnostics_handle handle, Operation operation) {
    if (!handle) return GUANCE_DIAGNOSTICS_INVALID;
    try { return operation(*static_cast<Collector*>(handle)); }
    catch (const std::invalid_argument&) { return GUANCE_DIAGNOSTICS_INVALID; }
    catch (const std::out_of_range&) { return GUANCE_DIAGNOSTICS_NOT_FOUND; }
    catch (...) { static_cast<Collector*>(handle)->api_io_error(); return GUANCE_DIAGNOSTICS_IO_ERROR; }
}
}
extern "C" {
void guance_diagnostics_config_init(guance_diagnostics_config* config) {
    if (!config) return;
    *config = {}; config->struct_size = sizeof(*config); config->version = GUANCE_DIAGNOSTICS_CONFIG_VERSION;
    config->session_max_bytes = 20 * 1024 * 1024; config->directory_max_bytes = 100 * 1024 * 1024;
    config->retention_days = 7; config->detail_queue_capacity = 1024;
}
int guance_diagnostics_open(const guance_diagnostics_config* config, guance_diagnostics_handle* handle) {
    if (!handle) return GUANCE_DIAGNOSTICS_INVALID;
    *handle = nullptr;
    if (!config || config->struct_size < sizeof(*config) || config->version != GUANCE_DIAGNOSTICS_CONFIG_VERSION || !config->directory || !*config->directory ||
        config->session_max_bytes < summary_reserve + 1024 || config->directory_max_bytes < config->session_max_bytes ||
        config->retention_days == 0 || config->retention_days > 36500 || config->detail_queue_capacity == 0 || config->detail_queue_capacity > 65536) return GUANCE_DIAGNOSTICS_INVALID;
    try { *handle = new Collector(*config); return GUANCE_DIAGNOSTICS_OK; }
    catch (const std::invalid_argument&) { return GUANCE_DIAGNOSTICS_INVALID; }
    catch (const std::logic_error&) { return GUANCE_DIAGNOSTICS_BUSY; }
    catch (...) { return GUANCE_DIAGNOSTICS_IO_ERROR; }
}
void guance_diagnostics_close(guance_diagnostics_handle handle) { if (handle) delete static_cast<Collector*>(handle); }
int guance_diagnostics_start(guance_diagnostics_handle h) { return invoke(h, [](Collector& c) { return c.start(); }); }
int guance_diagnostics_stop(guance_diagnostics_handle h) { return invoke(h, [](Collector& c) { return c.stop(); }); }
int guance_diagnostics_set_phase(guance_diagnostics_handle h, uint32_t phase) { return invoke(h, [&](Collector& c) { return c.set_phase(phase); }); }
int guance_diagnostics_status(guance_diagnostics_handle h, char* b, size_t n, size_t* r) { return invoke(h, [&](Collector& c) { return copy_json(c.status(), b, n, r); }); }
int guance_diagnostics_sessions(guance_diagnostics_handle h, char* b, size_t n, size_t* r) { return invoke(h, [&](Collector& c) { return copy_json(c.sessions(), b, n, r); }); }
int guance_diagnostics_summary(guance_diagnostics_handle h, const char* id, char* b, size_t n, size_t* r) { if (!id) return GUANCE_DIAGNOSTICS_INVALID; return invoke(h, [&](Collector& c) { return copy_json(c.summary(id), b, n, r); }); }
int guance_diagnostics_records(guance_diagnostics_handle h, const char* id, uint64_t offset, uint32_t limit, char* b, size_t n, size_t* r) { if (!id || limit == 0 || limit > 1000) return GUANCE_DIAGNOSTICS_INVALID; return invoke(h, [&](Collector& c) { return copy_json(c.records(id, offset, limit), b, n, r); }); }
int guance_diagnostics_export(guance_diagnostics_handle h, const char* id, const char* destination) { if (!id || !destination || !*destination) return GUANCE_DIAGNOSTICS_INVALID; return invoke(h, [&](Collector& c) { return c.export_session(id, fs::u8path(destination)); }); }
int guance_diagnostics_delete(guance_diagnostics_handle h, const char* id) { if (!id) return GUANCE_DIAGNOSTICS_INVALID; return invoke(h, [&](Collector& c) { return c.remove_session(id); }); }
int guance_diagnostics_cleanup(guance_diagnostics_handle h) { return invoke(h, [](Collector& c) { return c.cleanup(); }); }
}
