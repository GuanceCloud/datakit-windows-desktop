#include "replay_module.h"

#include "queue_store.h"
#include "rum_core.h"
#include "sdk_version.h"
#include "transport.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cctype>
#include <deque>
#include <iomanip>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>
#include <unordered_map>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#define GUANCE_REPLAY_EXPORT extern "C" __declspec(dllexport)
#else
#define GUANCE_REPLAY_EXPORT extern "C"
#endif

namespace guance::rum {
namespace {

constexpr int64_t kSegmentFlushMilliseconds = 5000;
constexpr int64_t kCoalesceMilliseconds = 200;
constexpr std::size_t kErrorBufferBytes = 8 * 1024 * 1024;
constexpr std::size_t kErrorBufferSegments = 128;
constexpr int64_t kEnvelopeAllowanceBytes = 64LL * 1024;
constexpr std::size_t kMaxBrowserRecordBytes = 1024 * 1024;
constexpr const char* kSdkName = "df_windows_rum_sdk";

const char* nonnull(const char* value) { return value == nullptr ? "" : value; }
int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
std::string uuid32() {
    static thread_local std::mt19937_64 generator(std::random_device{}());
    std::ostringstream result;
    result << std::hex << std::setfill('0') << std::setw(16) << generator()
           << std::setw(16) << generator();
    return result.str();
}
bool hit_rate(double rate) {
    if (rate <= 0) return false;
    if (rate >= 1) return true;
    static thread_local std::mt19937_64 generator(std::random_device{}());
    return std::uniform_real_distribution<double>(0, 1)(generator) < rate;
}
int replay_int(double value) {
    return std::isfinite(value) ? std::max(0, static_cast<int>(std::llround(value))) : 0;
}
std::string json_escape(const std::string& value) {
    std::ostringstream out;
    for (const unsigned char c : value) {
        switch (c) {
        case '\\': out << "\\\\"; break;
        case '"': out << "\\\""; break;
        case '\n': out << "\\n"; break;
        case '\r': out << "\\r"; break;
        case '\t': out << "\\t"; break;
        default:
            if (c < 0x20) out << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c);
            else out << static_cast<char>(c);
        }
    }
    return out.str();
}
std::string normalize_id(const std::string& value) {
    if (value.size() != 32 ||
        !std::all_of(value.begin(), value.end(), [](unsigned char c) { return std::isxdigit(c) != 0; })) {
        return value;
    }
    return value.substr(0, 8) + "-" + value.substr(8, 4) + "-" +
        value.substr(12, 4) + "-" + value.substr(16, 4) + "-" + value.substr(20);
}
std::string zlib_store(const std::string& value) {
    constexpr std::size_t max_block = 65535;
    std::string result;
    result.reserve(value.size() + 6 + ((value.size() / max_block) + 1) * 5);
    result.push_back(static_cast<char>(0x78));
    result.push_back(static_cast<char>(0x01));
    uint32_t a = 1, b = 0;
    std::size_t offset = 0;
    do {
        const auto length = std::min(max_block, value.size() - offset);
        const auto inverse = static_cast<uint16_t>(~static_cast<uint16_t>(length));
        result.push_back(offset + length == value.size() ? '\x01' : '\x00');
        result.push_back(static_cast<char>(length & 0xff));
        result.push_back(static_cast<char>((length >> 8) & 0xff));
        result.push_back(static_cast<char>(inverse & 0xff));
        result.push_back(static_cast<char>((inverse >> 8) & 0xff));
        result.append(value, offset, length);
        for (std::size_t i = offset; i < offset + length; ++i) {
            a = (a + static_cast<unsigned char>(value[i])) % 65521;
            b = (b + a) % 65521;
        }
        offset += length;
    } while (offset < value.size());
    const auto checksum = (b << 16) | a;
    result.push_back(static_cast<char>((checksum >> 24) & 0xff));
    result.push_back(static_cast<char>((checksum >> 16) & 0xff));
    result.push_back(static_cast<char>((checksum >> 8) & 0xff));
    result.push_back(static_cast<char>(checksum & 0xff));
    return result;
}
std::string field(const std::string& boundary, const char* name, const std::string& value) {
    return "--" + boundary + "\r\nContent-Disposition: form-data; name=\"" + name + "\"\r\n\r\n" + value + "\r\n";
}
std::string file_field(const std::string& boundary, const std::string& name, const std::string& value) {
    return "--" + boundary + "\r\nContent-Disposition: form-data; name=\"segment\"; filename=\"" +
        name + "\"\r\nContent-Type: application/octet-stream\r\n\r\n" + value + "\r\n";
}

struct Record {
    int64_t timestamp_ms;
    std::string json;
    std::string coalesce_key;
};
struct Segment {
    std::chrono::steady_clock::time_point created;
    std::string content_type;
    std::string body;
    std::size_t bytes() const { return content_type.size() + body.size(); }
};

class ReplayEngine {
public:
    ReplayEngine(const ReplayModuleConfig& input, const ReplayModuleHost& host)
        : host_(host), session_id_(nonnull(input.session_id)),
          app_id_(nonnull(input.app_id)), service_(nonnull(input.service)),
          env_(nonnull(input.env)), version_(nonnull(input.version)),
          scope_(nonnull(input.cache_scope)), cache_root_(nonnull(input.cache_root)),
          sample_rate_(input.sample_rate), error_rate_(input.on_error_sample_rate),
          record_limit_(input.segment_record_limit), bytes_limit_(input.segment_bytes_limit),
          flush_interval_ms_(input.flush_interval_ms) {
        transport_config_.dataway_url = nonnull(input.dataway_url);
        transport_config_.datakit_url = nonnull(input.datakit_url);
        transport_config_.client_token = nonnull(input.client_token);
        transport_config_.rum_app_id = app_id_;
        transport_config_.service_name = service_;
        transport_config_.env = env_;
        transport_config_.version = version_;
        transport_config_.proxy_url = nonnull(input.proxy_url);
        transport_config_.http_timeout_ms = input.http_timeout_ms;
        transport_config_.compress_intake_requests = input.compress_intake_requests != 0;
        transport_config_.debug = input.debug != 0;
        sampled_ = hit_rate(sample_rate_);
        error_sampled_ = !sampled_ && hit_rate(error_rate_);
        recording_ = sampled_ || error_sampled_;
        const CacheQuotaCallbacks quota_callbacks{
            host_.context, host_.reserve_cache, host_.move_cache, host_.release_cache};
        quota_ = std::make_shared<CacheQuota>(
            cache_root_, input.max_cache_bytes, input.max_cache_files, quota_callbacks);
        queue_ = std::make_unique<QueueStore>(
            cache_root_, "replay", QueueStreamKind::replay, quota_, 1,
            bytes_limit_ + kEnvelopeAllowanceBytes, input.max_cache_age_seconds,
            false, true, QueueStore::DurabilityFlush{}, scope_);
    }

    void start() {
        std::lock_guard lock(mutex_);
        clear_error_buffer();
        sampled_ = true;
        recording_ = true;
        snapshot();
    }
    void stop() {
        std::lock_guard lock(mutex_);
        recording_ = false;
        clear_error_buffer();
        // Preserve ordinary segments, but never persist speculative history on stop.
        if (sampled_) flush_pending();
        else reset_pending();
    }
    void start_view(const char* id) {
        std::lock_guard lock(mutex_);
        flush_pending();
        view_id_ = nonnull(id);
        index_in_view_ = 0;
        snapshot();
    }
    void stop_view() {
        std::lock_guard lock(mutex_);
        flush_pending();
        view_id_.clear();
    }
    void notify_error() {
        std::lock_guard lock(mutex_);
        if (!recording_ || sampled_ || !error_sampled_) return;
        flush_pending();
        trim_error_buffer();
        sampled_ = true;
        bool ready = false;
        for (const auto& segment : error_buffer_) {
            const auto outcome = queue_->enqueue(segment.content_type + "\n" + segment.body);
            ready = ready || outcome.batch_became_ready;
        }
        clear_error_buffer();
        if (ready) wake();
        snapshot();
    }
    void register_window(uintptr_t hwnd) {
        std::lock_guard lock(mutex_);
        prune_windows();
        if (!valid_window(hwnd)) return;
        // Repeated framework Expose events must not replace its wireframes.
        if (std::find(windows_.begin(), windows_.end(), hwnd) != windows_.end()) return;
        windows_.push_back(hwnd);
        snapshot();
    }
    void capture_click(uintptr_t hwnd, const char* target, double x, double y) {
        std::lock_guard lock(mutex_);
        const auto now = now_ms();
        const bool hidden = is_hidden(hwnd);
        const auto touch = touch_privacy_.find(hwnd);
        const bool hide_touch = touch != touch_privacy_.end() && touch->second == GUANCE_RUM_REPLAY_TOUCH_HIDE;
        const auto safe_target = hidden || hide_touch ? std::string{"hidden"} : std::string{nonnull(target)};
        if (hidden || hide_touch) x = y = 0;
        std::ostringstream record;
        record << "{\"type\":11,\"timestamp\":" << now
               << ",\"data\":{\"source\":2,\"target\":\"" << json_escape(safe_target)
               << "\",\"positions\":[{\"id\":0,\"x\":" << replay_int(x)
               << ",\"y\":" << replay_int(y) << ",\"timestamp\":" << now << "}]}}";
        add_record(record.str(), false, now, "click:" + safe_target);
    }
    void capture_input(uintptr_t hwnd, const char* target) {
        std::lock_guard lock(mutex_);
        const auto now = now_ms();
        const auto safe_target = is_hidden(hwnd) ? std::string{"hidden"} : std::string{nonnull(target)};
        std::ostringstream record;
        record << "{\"type\":11,\"timestamp\":" << now
               << ",\"data\":{\"source\":0,\"adds\":[],\"removes\":[],\"updates\":[],\"event_type\":\"input\",\"target\":\""
               << json_escape(safe_target) << "\",\"x\":0,\"y\":0}}";
        add_record(record.str(), false, now, "input:" + safe_target);
    }
    void capture_resize(uintptr_t, const char* target, double width, double height) {
        std::lock_guard lock(mutex_);
        const auto now = now_ms();
        std::ostringstream record;
        record << "{\"type\":11,\"timestamp\":" << now
               << ",\"data\":{\"source\":4,\"target\":\"" << json_escape(nonnull(target))
               << "\",\"width\":" << replay_int(width) << ",\"height\":" << replay_int(height) << "}}";
        add_record(record.str(), false, now, "resize:" + std::string{nonnull(target)});
    }
    bool capture_browser(const char* session, const char* view, const char* json, std::size_t length, int64_t timestamp, bool full) {
        // The legacy Session argument is optional; Native Core owns session_id_.
        (void)session;
        if (!view || !json || timestamp <= 0 || length < 2 || length > kMaxBrowserRecordBytes) return false;
        const std::string view_id(view);
        if (view_id.empty() || view_id.size() > 128 ||
            std::any_of(view_id.begin(), view_id.end(), [](unsigned char c) { return std::iscntrl(c) != 0; }) ||
            std::find(json, json + length, '\0') != json + length) return false;
        std::string record(json, length);
        const auto first = std::find_if_not(record.begin(), record.end(), [](unsigned char c) { return std::isspace(c) != 0; });
        const auto last = std::find_if_not(record.rbegin(), record.rend(), [](unsigned char c) { return std::isspace(c) != 0; });
        if (first == record.end() || last == record.rend() || *first != '{' || *last != '}') return false;
        std::lock_guard lock(mutex_);
        if (!recording_) return false;
        add_record(std::move(record), full, timestamp, {}, view_id);
        return true;
    }
    bool capture_framework(const char* source, const char* view, const char* json,
                           std::size_t length, int64_t timestamp, bool full,
                           const char* coalesce_key) {
        if (!source || !json || timestamp <= 0 || length < 2 || length > kMaxBrowserRecordBytes) return false;
        const std::string framework_source(source);
        if (framework_source.empty() || framework_source.size() > 32 ||
            std::any_of(framework_source.begin(), framework_source.end(), [](unsigned char c) {
                return !(std::isalnum(c) != 0 || c == '_' || c == '-');
            })) return false;
        const std::string view_id(nonnull(view));
        if (view_id.size() > 128 ||
            std::any_of(view_id.begin(), view_id.end(), [](unsigned char c) { return std::iscntrl(c) != 0; })) return false;
        std::string key(nonnull(coalesce_key));
        if (key.size() > 256 ||
            std::any_of(key.begin(), key.end(), [](unsigned char c) { return std::iscntrl(c) != 0; }) ||
            std::find(json, json + length, '\0') != json + length) return false;
        std::string record(json, length);
        const auto first = std::find_if_not(record.begin(), record.end(), [](unsigned char c) { return std::isspace(c) != 0; });
        const auto last = std::find_if_not(record.rbegin(), record.rend(), [](unsigned char c) { return std::isspace(c) != 0; });
        if (first == record.end() || last == record.rend() || *first != '{' || *last != '}') return false;
        std::lock_guard lock(mutex_);
        if (!recording_) return false;
        if (!key.empty()) key = framework_source + ":" + key;
        add_record(std::move(record), full, timestamp, std::move(key), view_id);
        return true;
    }
    void set_text_privacy(uintptr_t hwnd, guance_rum_session_replay_text_privacy value) {
        if (!valid_window(hwnd)) return;
        std::lock_guard lock(mutex_);
        text_privacy_[hwnd] = value;
    }
    void set_touch_privacy(uintptr_t hwnd, guance_rum_session_replay_touch_privacy value) {
        if (!valid_window(hwnd)) return;
        std::lock_guard lock(mutex_);
        touch_privacy_[hwnd] = value;
    }
    void set_hidden(uintptr_t hwnd, bool value) {
        if (!valid_window(hwnd)) return;
        std::lock_guard lock(mutex_);
        hidden_[hwnd] = value;
    }
    void flush() {
        std::lock_guard lock(mutex_);
        flush_pending();
    }
    int upload_one(int64_t* retry_after_ms) {
        std::lock_guard upload_lock(upload_mutex_);
        {
            std::lock_guard lock(mutex_);
            if (!error_buffer_.empty()) trim_error_buffer();
            // A host can set privacy on child HWNDs without registering a replay window.
            const auto now = std::chrono::steady_clock::now();
            if (now >= next_window_prune_) {
                prune_windows();
                next_window_prune_ = now + std::chrono::seconds(30);
            }
            if (!pending_.empty() && now_ms() - pending_start_ms_ >= flush_interval_ms_) flush_pending();
        }
        if (std::chrono::steady_clock::now() < retry_at_) {
            *retry_after_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                retry_at_ - std::chrono::steady_clock::now()).count();
            return 2;
        }
        auto batch = queue_->acquire();
        if (!batch) return 0;
        const auto separator = batch.lines.front().find('\n');
        if (separator == std::string::npos) {
            queue_->complete(batch.lease_id);
            return 1;
        }
        const auto content_type = batch.lines.front().substr(0, separator);
        const auto body = batch.lines.front().substr(separator + 1);
        if (host_.reserve_upload != nullptr &&
            !host_.reserve_upload(host_.context, static_cast<int64_t>(body.size()), retry_after_ms)) {
            queue_->abandon(batch.lease_id);
            return 2;
        }
        const auto result = send_session_replay_to_dataway(
            transport_config_, content_type, body, retry_attempts_);
        {
            std::lock_guard lock(mutex_);
            state_.last_upload_status_code = result.status_code;
            state_.last_upload_error_code = result.error_code;
            state_.last_upload_latency_ms = result.latency_ms;
            if (result.retry_later) ++state_.upload_retry_count;
            else if (result.delete_from_queue && result.status_code >= 200 && result.status_code < 300)
                ++state_.upload_success_count;
            else ++state_.upload_terminal_failure_count;
        }
        if (result.delete_from_queue) queue_->complete(batch.lease_id);
        else queue_->abandon(batch.lease_id);
        if (result.retry_later) {
            const auto attempt = std::min(retry_attempts_++, uint32_t{6});
            *retry_after_ms = std::max<int64_t>(result.retry_after_ms, 1000LL * (1LL << attempt));
            retry_at_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(*retry_after_ms);
            return 2;
        }
        retry_attempts_ = 0;
        retry_at_ = {};
        return 1;
    }
    ReplayModuleState state() {
        std::lock_guard lock(mutex_);
        auto result = state_;
        result.size = sizeof(result);
        result.sampled = sampled_ ? 1 : 0;
        result.error_sampled = error_sampled_ ? 1 : 0;
        result.recording = recording_ ? 1 : 0;
        return result;
    }

private:
    friend struct ReplayWindowTest;
    static bool valid_window(uintptr_t value) {
#if defined(_WIN32)
        return value != 0 && IsWindow(reinterpret_cast<HWND>(value));
#else
        return value != 0;
#endif
    }
    bool is_hidden(uintptr_t hwnd) const {
        const auto it = hidden_.find(hwnd);
        return it != hidden_.end() && it->second;
    }
    void prune_windows() {
        windows_.erase(std::remove_if(windows_.begin(), windows_.end(),
            [](uintptr_t value) { return !valid_window(value); }), windows_.end());
        auto prune = [](auto& overrides) {
            for (auto it = overrides.begin(); it != overrides.end();) {
                if (!valid_window(it->first)) it = overrides.erase(it);
                else ++it;
            }
        };
        prune(hidden_);
        prune(touch_privacy_);
        prune(text_privacy_);
    }
    void wake() { if (host_.wake_upload) host_.wake_upload(host_.context); }
    std::string snapshot_record(int64_t timestamp) {
        prune_windows();
        std::vector<uintptr_t> windows = windows_;
#if defined(_WIN32)
        if (windows.empty()) {
            struct Context { DWORD pid; std::vector<uintptr_t>* windows; } context{GetCurrentProcessId(), &windows};
            EnumWindows([](HWND hwnd, LPARAM value) -> BOOL {
                auto* context = reinterpret_cast<Context*>(value);
                DWORD pid = 0;
                GetWindowThreadProcessId(hwnd, &pid);
                if (pid == context->pid && IsWindowVisible(hwnd))
                    context->windows->push_back(reinterpret_cast<uintptr_t>(hwnd));
                return TRUE;
            }, reinterpret_cast<LPARAM>(&context));
        }
#endif
        std::ostringstream wireframes;
        int id = 1;
        bool first = true;
#if defined(_WIN32)
        for (const auto value : windows) {
            const auto hwnd = reinterpret_cast<HWND>(value);
            if (!hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd)) continue;
            RECT rect{};
            if (!GetWindowRect(hwnd, &rect) || rect.right <= rect.left || rect.bottom <= rect.top) continue;
            if (!first) wireframes << ",";
            first = false;
            wireframes << "{\"id\":" << id++ << ",\"type\":\"placeholder\",\"x\":"
                       << std::max<LONG>(0, rect.left) << ",\"y\":" << std::max<LONG>(0, rect.top)
                       << ",\"width\":" << std::max<LONG>(0, rect.right - rect.left)
                       << ",\"height\":" << std::max<LONG>(0, rect.bottom - rect.top)
                       << ",\"label\":\"Window\"}";
        }
#endif
        // A View may start before its first window is shown. Publishing a 0x0
        // full snapshot here makes the player initialize an unusable viewport.
        // Wait for window registration or a framework snapshot with real content.
        if (first) return {};
        std::ostringstream record;
        record << "{\"type\":10,\"timestamp\":" << timestamp
               << ",\"data\":{\"wireframes\":[" << wireframes.str() << "]}}";
        return record.str();
    }
    void snapshot() {
        if (!recording_ || view_id_.empty()) return;
        const auto timestamp = now_ms();
        add_record(snapshot_record(timestamp), true, timestamp);
    }
    void add_record(std::string json, bool full, int64_t timestamp, std::string key = {}, std::string view = {}) {
        if (!recording_ || json.empty() || (view.empty() && view_id_.empty())) return;
        if (!pending_.empty() && pending_view_ != view) flush_pending();
        if (pending_.empty()) pending_view_ = view;
        if (!key.empty()) {
            for (auto it = pending_.rbegin(); it != pending_.rend(); ++it) {
                if (it->coalesce_key == key && timestamp >= it->timestamp_ms &&
                    timestamp - it->timestamp_ms <= kCoalesceMilliseconds) {
                    pending_bytes_ -= it->json.size();
                    it->json = std::move(json);
                    it->timestamp_ms = timestamp;
                    pending_bytes_ += it->json.size();
                    pending_end_ms_ = std::max(pending_end_ms_, timestamp);
                    return;
                }
            }
        }
        if (pending_.empty()) {
            pending_start_ms_ = timestamp;
            pending_end_ms_ = timestamp;
            pending_bytes_ = 0;
            pending_full_ = false;
        }
        pending_end_ms_ = std::max(pending_end_ms_, timestamp);
        pending_full_ = pending_full_ || full;
        pending_bytes_ += json.size() + 1;
        pending_.push_back({timestamp, std::move(json), std::move(key)});
        if (static_cast<int>(pending_.size()) >= record_limit_ ||
            pending_bytes_ >= static_cast<std::size_t>(bytes_limit_) ||
            pending_end_ms_ - pending_start_ms_ >= kSegmentFlushMilliseconds) flush_pending();
    }
    void flush_pending() {
        if (pending_.empty()) return;
        std::ostringstream records;
        records << "[";
        for (std::size_t i = 0; i < pending_.size(); ++i) {
            if (i != 0) records << ",";
            records << pending_[i].json;
        }
        records << "]";
        const auto view = pending_view_.empty() ? view_id_ : pending_view_;
        if (!view.empty()) {
            if (segment_view_ != view) {
                segment_view_ = view;
                index_in_view_ = 0;
            }
            const auto index = index_in_view_++;
            const auto boundary = "guance-rum-replay-" + uuid32();
            std::ostringstream segment;
            segment << "{\"application\":{\"id\":\"" << json_escape(normalize_id(app_id_))
                    << "\"},\"session\":{\"id\":\"" << json_escape(normalize_id(session_id_))
                    << "\"},\"view\":{\"id\":\"" << json_escape(normalize_id(view))
                    << "\"},\"start\":" << pending_start_ms_ << ",\"end\":" << pending_end_ms_
                    << ",\"records_count\":" << pending_.size() << ",\"index_in_view\":" << index
                    << ",\"has_full_snapshot\":" << (pending_full_ ? "true" : "false")
                    << ",\"source\":\"windows\",\"records\":" << records.str() << "}\n";
            const auto segment_json = segment.str();
            const auto compressed = zlib_store(segment_json);
            std::string body;
            body.reserve(compressed.size() + 1024);
            body += field(boundary, "records_count", std::to_string(pending_.size()));
            body += field(boundary, "index_in_view", std::to_string(index));
            body += field(boundary, "source", "windows");
            body += field(boundary, "sdk_name", kSdkName);
            body += field(boundary, "sdk_version", GUANCE_WINDOWS_NATIVE_SDK_VERSION);
            body += field(boundary, "start", std::to_string(pending_start_ms_));
            body += field(boundary, "end", std::to_string(pending_end_ms_));
            body += field(boundary, "app_id", app_id_);
            body += field(boundary, "view_id", view);
            body += field(boundary, "session_id", session_id_);
            body += field(boundary, "env", env_);
            body += field(boundary, "service", service_);
            body += field(boundary, "version", version_);
            body += field(boundary, "raw_segment_size", std::to_string(segment_json.size()));
            body += field(boundary, "has_full_snapshot", pending_full_ ? "true" : "false");
            body += file_field(boundary, view, compressed);
            body += "--" + boundary + "--\r\n";
            enqueue_segment("multipart/form-data; boundary=" + boundary, std::move(body));
        }
        reset_pending();
    }
    void reset_pending() {
        pending_.clear();
        pending_view_.clear();
        pending_full_ = false;
        pending_bytes_ = 0;
        pending_start_ms_ = pending_end_ms_ = 0;
    }
    void clear_error_buffer() {
        error_buffer_.clear();
        error_buffer_bytes_ = 0;
    }
    void trim_error_buffer() {
        const auto cutoff = std::chrono::steady_clock::now() - std::chrono::seconds(60);
        while (!error_buffer_.empty() &&
               (error_buffer_.front().created < cutoff ||
                error_buffer_.size() > kErrorBufferSegments || error_buffer_bytes_ > kErrorBufferBytes)) {
            error_buffer_bytes_ -= error_buffer_.front().bytes();
            error_buffer_.pop_front();
        }
    }
    void enqueue_segment(std::string content_type, std::string body) {
        if (sampled_) {
            const auto outcome = queue_->enqueue(content_type + "\n" + body);
            if (outcome.batch_became_ready) wake();
        } else if (error_sampled_) {
            error_buffer_.push_back({std::chrono::steady_clock::now(), std::move(content_type), std::move(body)});
            error_buffer_bytes_ += error_buffer_.back().bytes();
            trim_error_buffer();
        }
    }

    ReplayModuleHost host_;
    Config transport_config_;
    std::string session_id_, app_id_, service_, env_, version_, scope_, cache_root_;
    double sample_rate_, error_rate_;
    int record_limit_, flush_interval_ms_;
    int64_t bytes_limit_;
    std::shared_ptr<CacheQuota> quota_;
    std::unique_ptr<QueueStore> queue_;
    std::mutex mutex_, upload_mutex_;
    bool sampled_ = false, error_sampled_ = false, recording_ = false;
    std::string view_id_, pending_view_, segment_view_;
    int index_in_view_ = 0;
    std::vector<Record> pending_;
    std::deque<Segment> error_buffer_;
    std::size_t error_buffer_bytes_ = 0;
    std::vector<uintptr_t> windows_;
    std::chrono::steady_clock::time_point next_window_prune_{};
    std::unordered_map<uintptr_t, guance_rum_session_replay_text_privacy> text_privacy_;
    std::unordered_map<uintptr_t, guance_rum_session_replay_touch_privacy> touch_privacy_;
    std::unordered_map<uintptr_t, bool> hidden_;
    bool pending_full_ = false;
    std::size_t pending_bytes_ = 0;
    int64_t pending_start_ms_ = 0, pending_end_ms_ = 0;
    uint32_t retry_attempts_ = 0;
    std::chrono::steady_clock::time_point retry_at_{};
    ReplayModuleState state_{};
};

template <typename F> void safely(void* pointer, F&& action) noexcept {
    if (pointer == nullptr) return;
    try { action(*static_cast<ReplayEngine*>(pointer)); } catch (...) { }
}
template <typename F> int safely_result(void* pointer, F&& action) noexcept {
    if (pointer == nullptr) return 0;
    try { return action(*static_cast<ReplayEngine*>(pointer)); } catch (...) { return 0; }
}

const ReplayModuleApi api{
    sizeof(ReplayModuleApi), kReplayModuleAbi, GUANCE_WINDOWS_NATIVE_SDK_VERSION,
    [](const ReplayModuleConfig* config, const ReplayModuleHost* host) -> void* {
        if (!config || !host || config->size < sizeof(ReplayModuleConfig) ||
            host->size < sizeof(ReplayModuleHost) || config->abi_version != kReplayModuleAbi ||
            host->abi_version != kReplayModuleAbi ||
            host->reserve_cache == nullptr || host->move_cache == nullptr ||
            host->release_cache == nullptr) return nullptr;
        try { return new ReplayEngine(*config, *host); } catch (...) { return nullptr; }
    },
    [](void* p) { delete static_cast<ReplayEngine*>(p); },
    [](void* p) { safely(p, [](ReplayEngine& e) { e.start(); }); },
    [](void* p) { safely(p, [](ReplayEngine& e) { e.stop(); }); },
    [](void* p, const char* id) { safely(p, [&](ReplayEngine& e) { e.start_view(id); }); },
    [](void* p) { safely(p, [](ReplayEngine& e) { e.stop_view(); }); },
    [](void* p) { safely(p, [](ReplayEngine& e) { e.notify_error(); }); },
    [](void* p, uintptr_t hwnd) { safely(p, [&](ReplayEngine& e) { e.register_window(hwnd); }); },
    [](void* p, uintptr_t hwnd, const char* target, double x, double y) { safely(p, [&](ReplayEngine& e) { e.capture_click(hwnd, target, x, y); }); },
    [](void* p, uintptr_t hwnd, const char* target) { safely(p, [&](ReplayEngine& e) { e.capture_input(hwnd, target); }); },
    [](void* p, uintptr_t hwnd, const char* target, double width, double height) { safely(p, [&](ReplayEngine& e) { e.capture_resize(hwnd, target, width, height); }); },
    [](void* p, const char* session, const char* view, const char* json, std::size_t length, int64_t timestamp, int full) {
        return safely_result(p, [&](ReplayEngine& e) { return e.capture_browser(session, view, json, length, timestamp, full != 0) ? 1 : 0; });
    },
    [](void* p, uintptr_t hwnd, guance_rum_session_replay_text_privacy value) { safely(p, [&](ReplayEngine& e) { e.set_text_privacy(hwnd, value); }); },
    [](void* p, uintptr_t hwnd, guance_rum_session_replay_touch_privacy value) { safely(p, [&](ReplayEngine& e) { e.set_touch_privacy(hwnd, value); }); },
    [](void* p, uintptr_t hwnd, int value) { safely(p, [&](ReplayEngine& e) { e.set_hidden(hwnd, value != 0); }); },
    [](void* p) { safely(p, [](ReplayEngine& e) { e.flush(); }); },
    [](void* p, int64_t* retry_after_ms) { return safely_result(p, [&](ReplayEngine& e) { return e.upload_one(retry_after_ms); }); },
    [](void* p, ReplayModuleState* state) {
        if (state == nullptr || state->size < sizeof(ReplayModuleState)) return;
        safely(p, [&](ReplayEngine& e) { *state = e.state(); });
    },
    [](void* p, const char* source, const char* view, const char* json, std::size_t length,
       int64_t timestamp, int full, const char* key) {
        return safely_result(p, [&](ReplayEngine& e) {
            return e.capture_framework(source, view, json, length, timestamp, full != 0, key) ? 1 : 0;
        });
    }
};

} // namespace
} // namespace guance::rum

GUANCE_REPLAY_EXPORT const guance::rum::ReplayModuleApi* guance_replay_get_api() {
    return &guance::rum::api;
}
