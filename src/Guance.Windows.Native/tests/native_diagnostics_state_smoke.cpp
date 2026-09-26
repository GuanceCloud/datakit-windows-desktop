#include "guance_diagnostics.h"
#include "self_traffic.h"
#include "diagnostics_json.h"
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <locale>
#include <thread>
#include <vector>
#if defined(_WIN32)
#include <psapi.h>
#endif
using namespace guance::diagnostics;
using guance::rum::TrafficAttempt;
namespace {
std::string json(const std::function<int(char*, size_t, size_t*)>& call) {
    size_t required = 0;
    assert(call(nullptr, 0, &required) == GUANCE_DIAGNOSTICS_BUFFER_TOO_SMALL);
    for (int attempt = 0; attempt < 5; ++attempt) {
        std::vector<char> buffer(required + 4096);
        const auto result = call(buffer.data(), buffer.size(), &required);
        if (result == GUANCE_DIAGNOSTICS_BUFFER_TOO_SMALL) continue;
        assert(result == GUANCE_DIAGNOSTICS_OK);
        std::string value(buffer.data()); assert(JsonValidator(value).valid()); return value;
    }
    assert(false); return {};
}
std::string status(guance_diagnostics_handle h) { return json([&](char* b, size_t n, size_t* r) { return guance_diagnostics_status(h, b, n, r); }); }
std::string id_of(guance_diagnostics_handle h) {
    const auto text = status(h); JsonValidator parser(text); assert(parser.valid());
    const auto value = parser.field("session_id"); assert(value.size() > 2); return value.substr(1, value.size() - 2);
}
std::string summary(guance_diagnostics_handle h, const std::string& id) {
    return json([&](char* b, size_t n, size_t* r) { return guance_diagnostics_summary(h, id.c_str(), b, n, r); });
}
uint64_t number(const std::string& text, const std::string& key) {
    const auto position = text.find(json_quote(key) + ":"); assert(position != std::string::npos);
    return std::stoull(text.substr(position + key.size() + 3));
}
void emit(unsigned count, uint32_t retry = 0) {
    for (unsigned i = 0; i < count; ++i) { TrafficAttempt attempt(GUANCE_DIAGNOSTICS_RUM, retry, 100); attempt.submitted(70); attempt.complete(200, 0, false); attempt.complete(200, 0, false); }
}
struct Grouping : std::numpunct<char> {
    char do_thousands_sep() const override { return ','; }
    std::string do_grouping() const override { return "\3"; }
};
#if defined(_WIN32)
void child(const std::string& mode, const fs::path& directory) {
    wchar_t executable[MAX_PATH]{}; assert(GetModuleFileNameW(nullptr, executable, MAX_PATH) > 0);
    auto command = std::wstring(L"\"") + executable + L"\" " + fs::u8path(mode).wstring() + L" \"" + directory.wstring() + L"\"";
    STARTUPINFOW startup{}; startup.cb = sizeof(startup); PROCESS_INFORMATION process{};
    assert(CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process));
    assert(WaitForSingleObject(process.hProcess, 10000) == WAIT_OBJECT_0);
    DWORD code = 1; assert(GetExitCodeProcess(process.hProcess, &code)); assert(code == 0);
    CloseHandle(process.hThread); CloseHandle(process.hProcess);
}
uint64_t cpu_100ns() {
    FILETIME creation{}, exit{}, kernel{}, user{};
    assert(GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user));
    ULARGE_INTEGER k{}, u{}; k.LowPart = kernel.dwLowDateTime; k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime; u.HighPart = user.dwHighDateTime; return k.QuadPart + u.QuadPart;
}
uint64_t working_set() {
    PROCESS_MEMORY_COUNTERS memory{}; memory.cb = sizeof(memory);
    assert(GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory))); return memory.WorkingSetSize;
}
void benchmark(const fs::path& output_path) {
    const auto root = fs::temp_directory_path() / ("guance-diag-benchmark-" + guance::rum::cache_owner_id());
    const auto text = root.u8string();
    guance_diagnostics_config config{}; guance_diagnostics_config_init(&config); config.directory = text.c_str();
    guance_diagnostics_handle handle = nullptr; assert(guance_diagnostics_open(&config, &handle) == 1);
    std::ostringstream output; output.imbue(std::locale::classic());
    output << "{\"scope\":\"synthetic_native_bridge_and_real_collector\",\"attempts_per_sample\":10000,\"sampling\":\"before_after_working_set_not_peak\",\"samples\":[";
    bool first = true;
    for (int repetition = 0; repetition < 3; ++repetition) {
        for (int enabled = 0; enabled < 2; ++enabled) {
            std::string id;
            if (enabled) { assert(guance_diagnostics_start(handle) == 1); id = id_of(handle); }
            const auto memory_before = working_set(); const auto cpu_before = cpu_100ns();
            const auto begin = std::chrono::steady_clock::now();
            emit(10000);
            const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - begin).count();
            const auto cpu_after = cpu_100ns(); const auto memory_after = working_set();
            const auto stop_begin = std::chrono::steady_clock::now();
            const auto stop_cpu_before = cpu_100ns();
            if (enabled) assert(guance_diagnostics_stop(handle) == 1);
            const auto stop_ns = enabled ? std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - stop_begin).count() : 0;
            const auto stop_cpu = enabled ? cpu_100ns() - stop_cpu_before : 0;
            const auto memory_after_stop = working_set();
            uint64_t disk = 0;
            if (enabled) for (const auto& entry : fs::directory_iterator(root / id)) disk += entry.file_size();
            if (!first) output << ','; first = false;
            output << "{\"repetition\":" << repetition << ",\"enabled\":" << (enabled ? "true" : "false")
                << ",\"elapsed_ns\":" << elapsed << ",\"process_cpu_100ns\":" << cpu_after - cpu_before
                << ",\"working_set_before_bytes\":" << memory_before << ",\"working_set_after_bytes\":" << memory_after
                << ",\"diagnostic_stop_ns\":" << stop_ns << ",\"diagnostic_stop_cpu_100ns\":" << stop_cpu
                << ",\"working_set_after_stop_bytes\":" << memory_after_stop << ",\"session_disk_bytes\":" << disk;
            if (enabled) {
                const auto details = summary(handle, id);
                output << ",\"omitted_records\":" << number(details, "omitted_records");
                assert(number(details, "rum.upload_end.observations") == 10000);
            }
            output << '}';
        }
    }
    output << "]}";
    guance_diagnostics_close(handle);
    { std::ofstream file(output_path, std::ios::binary); file << output.str(); assert(file.good()); }
    fs::remove_all(root);
    std::cout << "Synthetic native overhead evidence written\n";
}
#endif
}
int main(int argc, char** argv) {
#if defined(_WIN32)
    if (argc == 3) {
        if (std::string(argv[1]) == "--benchmark") { benchmark(fs::u8path(argv[2])); return 0; }
        guance_diagnostics_config config{}; guance_diagnostics_config_init(&config); config.directory = argv[2];
        guance_diagnostics_handle handle = nullptr;
        if (std::string(argv[1]) == "--lock-check") {
            assert(guance_diagnostics_open(&config, &handle) == GUANCE_DIAGNOSTICS_BUSY); return 0;
        }
        assert(std::string(argv[1]) == "--crash");
        assert(guance_diagnostics_open(&config, &handle) == 1); assert(guance_diagnostics_start(handle) == 1);
        emit(1);
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        ExitProcess(0); // Deliberately leave active checkpoint; OS releases directory lock.
    }
#else
    (void)argc; (void)argv;
#endif
    const auto root = fs::temp_directory_path() / ("guance-diag-state-" + guance::rum::cache_owner_id());
    const auto root_text = root.u8string();
    guance_diagnostics_config config{}; guance_diagnostics_config_init(&config); config.directory = root_text.c_str();
    config.session_max_bytes = summary_reserve + 2048; config.directory_max_bytes = config.session_max_bytes * 2; config.detail_queue_capacity = 1024;
    guance_diagnostics_handle h = nullptr, second = nullptr;
    assert(guance_diagnostics_open(&config, &h) == GUANCE_DIAGNOSTICS_OK);
    assert(status(h).find("\"collecting\":false") != std::string::npos);
    assert(guance_diagnostics_open(&config, &second) == GUANCE_DIAGNOSTICS_BUSY && second == nullptr);
#if defined(_WIN32)
    child("--lock-check", root);
#endif
    emit(2); // Default-off emissions must not enter a future session.
    assert(guance_diagnostics_start(h) == GUANCE_DIAGNOSTICS_OK);
    auto id = id_of(h);
    assert(guance_diagnostics_start(h) == GUANCE_DIAGNOSTICS_BUSY);
    assert(guance_diagnostics_delete(h, id.c_str()) == GUANCE_DIAGNOSTICS_BUSY);
    const auto old_locale = std::locale();
    std::locale::global(std::locale(old_locale, new Grouping));
    emit(100, 1);
    auto in_flight = std::make_unique<TrafficAttempt>(GUANCE_DIAGNOSTICS_LOG, 0, 50);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    assert(guance_diagnostics_set_phase(h, GUANCE_DIAGNOSTICS_DRAIN) == GUANCE_DIAGNOSTICS_OK);
    { TrafficAttempt attempt(GUANCE_DIAGNOSTICS_REPLAY, 0, 33); attempt.complete(503, 0, true); }
    assert(guance_diagnostics_stop(h) == GUANCE_DIAGNOSTICS_OK);
    const auto final = summary(h, id);
    assert(number(final, "rum.upload_end.observations") == 100);
    assert(number(final, "rum.retry_executed.observations") == 100);
    assert(number(final, "rum.upload_end.submitted_body_bytes") == 7000);
    assert(number(final, "in_flight_uploads") == 1);
    assert(number(final, "detail_records_omitted") > 0);
    assert(final.find("\"incomplete\":true") != std::string::npos);
    assert(final.find("\"request_body_bytes\":null") != std::string::npos);
    assert(number(final, "drain.replay.upload_end.observations") == 1);
    assert(number(final, "measured.log.upload_start.observations") == 1);
    std::locale::global(old_locale);
    uint64_t disk_bytes = 0; for (const auto& e : fs::directory_iterator(root / id)) disk_bytes += e.file_size();
    assert(disk_bytes <= config.session_max_bytes);
    auto records = json([&](char* b, size_t n, size_t* r) { return guance_diagnostics_records(h, id.c_str(), 0, 100, b, n, r); });
    auto tail = json([&](char* b, size_t n, size_t* r) { return guance_diagnostics_records(h, id.c_str(), 1000, 100, b, n, r); });
    assert(records != "[]" && tail == "[]");
    const auto exported = root.parent_path() / (root.filename().string() + "-export");
    const auto exported_text = exported.u8string();
    assert(guance_diagnostics_export(h, id.c_str(), exported_text.c_str()) == GUANCE_DIAGNOSTICS_OK);
    assert(guance_diagnostics_export(h, id.c_str(), exported_text.c_str()) == GUANCE_DIAGNOSTICS_INVALID);
    assert(fs::exists(exported / "summary.json"));
    assert(guance_diagnostics_start(h) == GUANCE_DIAGNOSTICS_OK);
    const auto next = id_of(h);
    in_flight->complete(200, 0, false); in_flight.reset(); emit(1);
    assert(guance_diagnostics_stop(h) == GUANCE_DIAGNOSTICS_OK);
    const auto next_summary = summary(h, next);
    assert(number(next_summary, "rum.upload_end.observations") == 1);
    assert(number(next_summary, "log.upload_end.observations") == 0);
    assert(summary(h, id) == final);
    assert(guance_diagnostics_delete(h, id.c_str()) == GUANCE_DIAGNOSTICS_OK);
    size_t required = 0; char short_buffer[2] = {'x', 'x'};
    assert(guance_diagnostics_summary(h, next.c_str(), short_buffer, sizeof(short_buffer), &required) == GUANCE_DIAGNOSTICS_BUFFER_TOO_SMALL && short_buffer[0] == 'x');
    assert(guance_diagnostics_summary(h, "../escape", nullptr, 0, &required) == GUANCE_DIAGNOSTICS_INVALID);
    guance_diagnostics_close(h); h = nullptr;

    // Exact root schema/identity validation, legal whitespace, and damaged recovery.
    const auto recovered_id = "session-" + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count()) + "-aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    fs::create_directory(root / recovered_id);
    { std::ofstream file(root / recovered_id / "summary.json"); file << "{\"schema_version\":10,\"session_id\":" << json_quote(recovered_id) << ",\"state\":\"stopped\"}"; }
    assert(!checkpoint_valid("{\"schema_version\":10,\"session_id\":" + json_quote(recovered_id) + ",\"state\":\"stopped\"}", recovered_id));
    assert(checkpoint_valid("{ \"schema_version\" : 1, \"session_id\" : " + json_quote(recovered_id) + ", \"state\" : \"stopped\" }", recovered_id));
    assert(!checkpoint_valid("{\"nested\":{\"schema_version\":1,\"session_id\":" + json_quote(recovered_id) + ",\"state\":\"stopped\"}}", recovered_id));
    assert(guance_diagnostics_open(&config, &h) == GUANCE_DIAGNOSTICS_OK);
    const auto recovered = summary(h, recovered_id);
    assert(recovered.find("\"state\":\"interrupted\"") != std::string::npos);
    assert(recovered.find("\"recovery\":\"unreadable_checkpoint\"") != std::string::npos);
    assert(status(h).find("\"collecting\":false") != std::string::npos);

#if defined(_WIN32)
    // A failed/partial append is latched: aggregation continues, details do not retry.
    assert(guance_diagnostics_start(h) == GUANCE_DIAGNOSTICS_OK);
    const auto failure_id = id_of(h);
    const auto denied = CreateFileW((root / failure_id / "events.jsonl").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    assert(denied != INVALID_HANDLE_VALUE);
    emit(1);
    for (int i = 0; i < 30 && number(status(h), "io_errors") == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    assert(number(status(h), "io_errors") > 0);
    CloseHandle(denied); emit(1);
    assert(guance_diagnostics_stop(h) == GUANCE_DIAGNOSTICS_IO_ERROR);
    const auto failed = summary(h, failure_id);
    assert(number(failed, "rum.upload_end.observations") == 2);
    assert(number(failed, "detail_records_omitted") == 2);
    assert(fs::file_size(root / failure_id / "events.jsonl") == 0);
#endif
    guance_diagnostics_close(h);
    // Directory reservation evicts inactive sessions before allocating another.
    config.directory_max_bytes = config.session_max_bytes;
    assert(guance_diagnostics_open(&config, &h) == 1);
    assert(guance_diagnostics_start(h) == 1);
    assert(!fs::exists(root / recovered_id));
    assert(guance_diagnostics_stop(h) == 1);
    guance_diagnostics_close(h);
    const auto expired_id = "session-1-aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    fs::create_directory(root / expired_id);
    { std::ofstream file(root / expired_id / "summary.json"); file << "{}"; }
    assert(guance_diagnostics_open(&config, &h) == 1);
    assert(!fs::exists(root / expired_id));
    guance_diagnostics_close(h);
#if defined(_WIN32)
    const auto crash_root = fs::path(root.wstring() + L"-crash");
    child("--crash", crash_root);
    const auto crash_text = crash_root.u8string(); config.directory = crash_text.c_str();
    assert(guance_diagnostics_open(&config, &h) == 1);
    const auto recovered_list = json([&](char* b, size_t n, size_t* r) { return guance_diagnostics_sessions(h, b, n, r); });
    assert(recovered_list.find("\"state\":\"interrupted\"") != std::string::npos);
    assert(status(h).find("\"collecting\":false") != std::string::npos);
    guance_diagnostics_close(h); fs::remove_all(crash_root);
#endif
    // Bridge overflow, ABI negotiation, and frozen late completion in isolation.
    uint64_t token = 0; assert(guance_diagnostics_bridge_start(1, &token));
    guance_diagnostics_bridge_snapshot snapshot{}; snapshot.struct_size = sizeof(snapshot); snapshot.version = 1;
    emit(3); assert(guance_diagnostics_bridge_snapshot_get(token, &snapshot)); assert(snapshot.queue_omitted == 2);
    uint32_t count = 99; guance_diagnostics_attempt event{};
    assert(!guance_diagnostics_bridge_poll(token, &event, 1, sizeof(event) - 1, 1, &count) && count == 99);
    assert(!guance_diagnostics_bridge_poll(token, &event, 1, sizeof(event), 2, &count));
    assert(guance_diagnostics_bridge_poll(token, &event, 1, sizeof(event), 1, &count) && count == 1);
    assert(guance_diagnostics_bridge_stop(token)); assert(guance_diagnostics_bridge_release(token));
    fs::remove_all(root); fs::remove_all(exported);
    std::cout << "native diagnostics lifecycle, bounds, recovery, ABI, privacy and IO tests passed\n";
}
