#include <windows.h>
#include <psapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <map>
#include <mutex>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "guance_sdk.h"
#include "self_traffic_session.h"

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace {

constexpr UINT kMutateMessage = WM_APP + 41;

std::string ToUtf8(const std::wstring& value) {
    if (value.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(
        CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        throw std::runtime_error("Unable to convert a command-line value to UTF-8.");
    }
    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), size, nullptr, nullptr);
    return result;
}

std::wstring ToWide(const std::string& value) {
    if (value.empty()) {
        return {};
    }
    const int size = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (size <= 0) {
        throw std::runtime_error("Unable to convert a UTF-8 value to UTF-16.");
    }
    std::wstring result(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), result.data(), size);
    return result;
}

std::string ReadText(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        throw std::runtime_error("Unable to read workload profile: " + path.string());
    }
    return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
}

std::string JsonEscape(const std::string& value) {
    std::ostringstream result;
    for (const unsigned char character : value) {
        switch (character) {
        case '\\': result << "\\\\"; break;
        case '"': result << "\\\""; break;
        case '\n': result << "\\n"; break;
        case '\r': result << "\\r"; break;
        case '\t': result << "\\t"; break;
        default:
            if (character < 0x20) {
                result << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                       << static_cast<int>(character) << std::dec;
            } else {
                result << static_cast<char>(character);
            }
        }
    }
    return result.str();
}

std::string Csv(const std::string& value) {
    std::string result = "\"";
    for (const char character : value) {
        result += character == '"' ? "\"\"" : std::string(1, character);
    }
    return result + "\"";
}

double Seconds(Clock::duration duration) {
    return std::chrono::duration<double>(duration).count();
}

double Microseconds(Clock::duration duration) {
    return std::chrono::duration<double, std::micro>(duration).count();
}

struct Options {
    std::string mode;
    std::string run_id;
    fs::path output;
    fs::path profile;
    fs::path sdk_dll;
    std::string intake_url;
    std::string rum_app_id = "windows-native-performance";
    std::string service_name = "windows-native-performance";
    std::string environment = "pre";
    std::string application_version;
    double duration_scale = 1.0;
    int64_t cache_max_bytes = 8LL * 1024 * 1024;
    int http_timeout_ms = 10000;
    int flush_timeout_seconds = 60;
    bool headless = false;
    bool skip_intake_control = false;
    bool skip_final_flush = false;
};

std::string EnvironmentValue(const char* name, const std::string& fallback) {
    char* raw = nullptr;
    size_t length = 0;
    if (_dupenv_s(&raw, &length, name) != 0 || raw == nullptr || *raw == '\0') {
        std::free(raw);
        return fallback;
    }
    std::string value(raw);
    std::free(raw);
    return value;
}

Options ParseOptions(int argc, wchar_t** argv) {
    std::map<std::string, std::string> values;
    bool headless = false;
    bool skip_intake_control = false;
    bool skip_final_flush = false;
    for (int index = 1; index < argc; ++index) {
        const std::string argument = ToUtf8(argv[index]);
        if (argument == "--headless") {
            headless = true;
            continue;
        }
        if (argument == "--skip-intake-control") {
            skip_intake_control = true;
            continue;
        }
        if (argument == "--skip-final-flush") {
            skip_final_flush = true;
            continue;
        }
        if (argument.rfind("--", 0) != 0 || index + 1 >= argc) {
            throw std::invalid_argument("Invalid native host argument: " + argument);
        }
        values[argument.substr(2)] = ToUtf8(argv[++index]);
    }
    const auto required = [&values](const std::string& name) {
        const auto iterator = values.find(name);
        if (iterator == values.end() || iterator->second.empty()) {
            throw std::invalid_argument("--" + name + " is required.");
        }
        return iterator->second;
    };

    Options options;
    options.mode = required("mode");
    if (options.mode != "disabled" && options.mode != "stable" && options.mode != "candidate") {
        throw std::invalid_argument("--mode must be disabled, stable, or candidate.");
    }
    options.run_id = required("run-id");
    options.rum_app_id = EnvironmentValue("GUANCE_PERF_RUM_APP_ID", options.rum_app_id);
    options.service_name = EnvironmentValue("GUANCE_PERF_SERVICE_NAME", options.service_name);
    options.environment = EnvironmentValue("GUANCE_PERF_ENV", options.environment);
    options.application_version = EnvironmentValue("GUANCE_PERF_VERSION", options.run_id);
    options.output = fs::absolute(fs::u8path(required("output")));
    options.profile = fs::absolute(fs::u8path(required("profile")));
    options.intake_url = required("intake-url");
    options.duration_scale = std::stod(required("duration-scale"));
    if (options.duration_scale <= 0 || options.duration_scale > 10) {
        throw std::invalid_argument("--duration-scale must be greater than 0 and no more than 10.");
    }
    if (const auto iterator = values.find("cache-max-bytes"); iterator != values.end()) {
        options.cache_max_bytes = std::stoll(iterator->second);
    }
    if (options.cache_max_bytes < 1024 * 1024) {
        throw std::invalid_argument("--cache-max-bytes must be at least 1048576.");
    }
    if (const auto iterator = values.find("http-timeout-ms"); iterator != values.end()) {
        options.http_timeout_ms = std::stoi(iterator->second);
    }
    if (options.http_timeout_ms < 100 || options.http_timeout_ms > 300000) {
        throw std::invalid_argument("--http-timeout-ms must be between 100 and 300000.");
    }
    if (const auto iterator = values.find("flush-timeout-seconds"); iterator != values.end()) {
        options.flush_timeout_seconds = std::stoi(iterator->second);
    }
    if (options.flush_timeout_seconds < 10 || options.flush_timeout_seconds > 600) {
        throw std::invalid_argument("--flush-timeout-seconds must be between 10 and 600.");
    }
    if (options.mode != "disabled") {
        options.sdk_dll = fs::absolute(fs::u8path(required("sdk-dll")));
        if (!fs::is_regular_file(options.sdk_dll)) {
            throw std::invalid_argument("The selected SDK DLL does not exist.");
        }
    }
    options.headless = headless;
    options.skip_intake_control = skip_intake_control;
    options.skip_final_flush = skip_final_flush;
    return options;
}

std::string ExtractString(const std::string& json, const std::string& name) {
    const std::regex expression("\\\"" + name + "\\\"\\s*:\\s*\\\"([^\\\"]*)\\\"");
    std::smatch match;
    if (!std::regex_search(json, match, expression)) {
        throw std::invalid_argument("Missing profile string: " + name);
    }
    return match[1].str();
}

double ExtractNumber(const std::string& json, const std::string& name) {
    const std::regex expression(
        "\\\"" + name + "\\\"\\s*:\\s*(-?(?:[0-9]+(?:\\.[0-9]+)?|\\.[0-9]+))");
    std::smatch match;
    if (!std::regex_search(json, match, expression)) {
        throw std::invalid_argument("Missing profile number: " + name);
    }
    return std::stod(match[1].str());
}

struct Phase {
    std::string name;
    double duration_seconds{};
    int intake_status_code{};
    double actions_per_second{};
    double logs_per_second{};
    double resources_per_second{};
    double ui_mutations_per_second{};
    double errors_per_second{};
    double long_tasks_per_second{};
};

struct Profile {
    std::string name;
    std::string calibration;
    int ui_node_count{};
    int field_count{};
    int field_value_length{};
    std::vector<Phase> phases;
};

Profile LoadProfile(const fs::path& path) {
    const std::string json = ReadText(path);
    Profile profile;
    profile.name = ExtractString(json, "name");
    profile.calibration = ExtractString(json, "calibration");
    profile.ui_node_count = static_cast<int>(ExtractNumber(json, "uiNodeCount"));
    profile.field_count = static_cast<int>(ExtractNumber(json, "fieldCount"));
    profile.field_value_length = static_cast<int>(ExtractNumber(json, "fieldValueLength"));

    const auto phases_position = json.find("\"phases\"");
    const auto array_start = json.find('[', phases_position);
    const auto array_end = json.rfind(']');
    if (phases_position == std::string::npos || array_start == std::string::npos ||
        array_end == std::string::npos || array_end <= array_start) {
        throw std::invalid_argument("The workload profile has no phases array.");
    }
    const std::string phase_json = json.substr(array_start + 1, array_end - array_start - 1);
    const std::regex object_expression("\\{([\\s\\S]*?)\\}");
    for (auto iterator = std::sregex_iterator(phase_json.begin(), phase_json.end(), object_expression);
         iterator != std::sregex_iterator(); ++iterator) {
        const std::string block = iterator->str();
        Phase phase;
        phase.name = ExtractString(block, "name");
        phase.duration_seconds = ExtractNumber(block, "durationSeconds");
        phase.intake_status_code = static_cast<int>(ExtractNumber(block, "intakeStatusCode"));
        phase.actions_per_second = ExtractNumber(block, "actionsPerSecond");
        phase.logs_per_second = ExtractNumber(block, "logsPerSecond");
        phase.resources_per_second = ExtractNumber(block, "resourcesPerSecond");
        phase.ui_mutations_per_second = ExtractNumber(block, "uiMutationsPerSecond");
        phase.errors_per_second = ExtractNumber(block, "errorsPerSecond");
        phase.long_tasks_per_second = ExtractNumber(block, "longTasksPerSecond");
        if (phase.duration_seconds <= 0 || phase.intake_status_code < 100 || phase.intake_status_code > 599) {
            throw std::invalid_argument("The workload profile contains an invalid phase.");
        }
        profile.phases.push_back(std::move(phase));
    }
    if (profile.ui_node_count <= 0 || profile.phases.empty()) {
        throw std::invalid_argument("The workload profile contains no UI nodes or phases.");
    }
    return profile;
}

class SdkApi {
public:
    ~SdkApi() {
        if (module_ != nullptr) {
            FreeLibrary(module_);
        }
    }

    SdkApi(const SdkApi&) = delete;
    SdkApi& operator=(const SdkApi&) = delete;
    SdkApi() = default;

    void Load(const fs::path& path) {
        module_ = LoadLibraryW(path.c_str());
        if (module_ == nullptr) {
            throw std::runtime_error("LoadLibrary failed for the selected SDK DLL: " + std::to_string(GetLastError()));
        }
#define LOAD(member, exported) member = Resolve<decltype(member)>(exported)
        LOAD(config_init, "guance_sdk_config_init");
        LOAD(get_version, "guance_sdk_get_version");
        LOAD(init, "guance_sdk_init");
        LOAD(shutdown, "guance_sdk_shutdown");
        LOAD(flush, "guance_sdk_flush");
        LOAD(get_diagnostics, "guance_sdk_get_diagnostics");
        LOAD(add_global_context, "guance_sdk_add_global_context");
        LOAD(add_rum_context, "guance_rum_add_rum_context");
        LOAD(trace_config_init, "guance_trace_config_init");
        LOAD(trace_context_init, "guance_trace_context_init");
        LOAD(trace_configure, "guance_trace_configure");
        LOAD(trace_create_context, "guance_trace_create_context");
        LOAD(log_config_init, "guance_log_config_init");
        LOAD(log_configure, "guance_log_configure");
        LOAD(log_add, "guance_log_add");
        LOAD(log_diagnostics_init, "guance_log_diagnostics_init");
        LOAD(log_get_diagnostics, "guance_log_get_diagnostics");
        LOAD(start_view, "guance_rum_start_view");
        LOAD(stop_view, "guance_rum_stop_view");
        LOAD(add_action, "guance_rum_add_action");
        LOAD(start_resource, "guance_rum_start_resource");
        LOAD(stop_resource, "guance_rum_stop_resource");
        LOAD(add_error, "guance_rum_add_error");
        LOAD(add_long_task, "guance_rum_add_long_task");
        LOAD(start_replay, "guance_rum_start_session_replay");
        LOAD(stop_replay, "guance_rum_stop_session_replay");
        LOAD(register_replay_window, "guance_rum_register_replay_window");
        LOAD(capture_replay_click, "guance_rum_capture_replay_click");
        LOAD(capture_replay_input, "guance_rum_capture_replay_input");
        LOAD(capture_replay_resize, "guance_rum_capture_replay_resize");
#undef LOAD
    }

    decltype(&guance_sdk_config_init) config_init{};
    decltype(&guance_sdk_get_version) get_version{};
    decltype(&guance_sdk_init) init{};
    decltype(&guance_sdk_shutdown) shutdown{};
    decltype(&guance_sdk_flush) flush{};
    decltype(&guance_sdk_get_diagnostics) get_diagnostics{};
    decltype(&guance_sdk_add_global_context) add_global_context{};
    decltype(&guance_rum_add_rum_context) add_rum_context{};
    decltype(&guance_trace_config_init) trace_config_init{};
    decltype(&guance_trace_context_init) trace_context_init{};
    decltype(&guance_trace_configure) trace_configure{};
    decltype(&guance_trace_create_context) trace_create_context{};
    decltype(&guance_log_config_init) log_config_init{};
    decltype(&guance_log_configure) log_configure{};
    decltype(&guance_log_add) log_add{};
    decltype(&guance_log_diagnostics_init) log_diagnostics_init{};
    decltype(&guance_log_get_diagnostics) log_get_diagnostics{};
    decltype(&guance_rum_start_view) start_view{};
    decltype(&guance_rum_stop_view) stop_view{};
    decltype(&guance_rum_add_action) add_action{};
    decltype(&guance_rum_start_resource) start_resource{};
    decltype(&guance_rum_stop_resource) stop_resource{};
    decltype(&guance_rum_add_error) add_error{};
    decltype(&guance_rum_add_long_task) add_long_task{};
    decltype(&guance_rum_start_session_replay) start_replay{};
    decltype(&guance_rum_stop_session_replay) stop_replay{};
    decltype(&guance_rum_register_replay_window) register_replay_window{};
    decltype(&guance_rum_capture_replay_click) capture_replay_click{};
    decltype(&guance_rum_capture_replay_input) capture_replay_input{};
    decltype(&guance_rum_capture_replay_resize) capture_replay_resize{};

private:
    template <typename T>
    T Resolve(const char* name) {
        const auto address = GetProcAddress(module_, name);
        if (address == nullptr) {
            throw std::runtime_error(std::string("The SDK DLL is missing export: ") + name);
        }
        return reinterpret_cast<T>(address);
    }

    HMODULE module_{};
};

struct Telemetry {
    int64_t rum_enqueued{};
    int64_t rum_upload_success{};
    int64_t rum_upload_retry{};
    int64_t rum_upload_terminal_failure{};
    int64_t replay_upload_success{};
    int64_t replay_upload_retry{};
    int64_t replay_upload_terminal_failure{};
    int64_t logs_enqueued{};
    int64_t logs_dropped{};
    int64_t log_upload_success{};
    int64_t log_upload_retry{};
    int64_t log_upload_terminal_failure{};
    int64_t cache_allocated_bytes{};
    int cache_file_count{};
};

struct LatencySample {
    double elapsed_seconds{};
    std::string phase;
    std::string operation;
    double microseconds{};
};

struct ProcessSample {
    double elapsed_seconds{};
    std::string phase;
    double cpu_one_core_percent{};
    double cpu_machine_percent{};
    uint64_t private_bytes{};
    uint64_t working_set_bytes{};
    DWORD thread_count{};
    DWORD handle_count{};
    Telemetry telemetry;
};

struct Generated {
    int64_t actions{};
    int64_t logs{};
    int64_t resources{};
    int64_t errors{};
    int64_t long_tasks{};
    int64_t ui_mutations{};
};

uint64_t FileTimeValue(const FILETIME& value) {
    ULARGE_INTEGER integer{};
    integer.LowPart = value.dwLowDateTime;
    integer.HighPart = value.dwHighDateTime;
    return integer.QuadPart;
}

DWORD CurrentProcessThreadCount() {
    DWORD count = 0;
    const DWORD process_id = GetCurrentProcessId();
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return 0;
    }
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    if (Thread32First(snapshot, &entry)) {
        do {
            if (entry.th32OwnerProcessID == process_id) {
                ++count;
            }
        } while (Thread32Next(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return count;
}

void SetIntakeStatus(const std::string& base_url, int status_code) {
    std::wstring url = ToWide(base_url);
    URL_COMPONENTS components{};
    components.dwStructSize = sizeof(components);
    components.dwHostNameLength = static_cast<DWORD>(-1);
    components.dwUrlPathLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &components)) {
        throw std::runtime_error("Unable to parse fake Intake URL.");
    }
    const std::wstring host(components.lpszHostName, components.dwHostNameLength);
    std::wstring path(components.lpszUrlPath, components.dwUrlPathLength);
    while (!path.empty() && path.back() == L'/') {
        path.pop_back();
    }
    path += L"/__control/status/" + std::to_wstring(status_code);

    const HINTERNET session = WinHttpOpen(
        L"GuanceNativePerformanceHarness/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == nullptr) {
        throw std::runtime_error("WinHttpOpen failed for fake Intake control.");
    }
    const HINTERNET connection = WinHttpConnect(session, host.c_str(), components.nPort, 0);
    const DWORD flags = components.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    const HINTERNET request = connection == nullptr ? nullptr : WinHttpOpenRequest(
        connection, L"POST", path.c_str(), nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    const bool sent = request != nullptr &&
        WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr);
    DWORD response_status = 0;
    DWORD response_status_size = sizeof(response_status);
    const bool queried = sent && WinHttpQueryHeaders(
        request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &response_status, &response_status_size,
        WINHTTP_NO_HEADER_INDEX);
    if (request != nullptr) WinHttpCloseHandle(request);
    if (connection != nullptr) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    if (!queried || response_status < 200 || response_status >= 300) {
        throw std::runtime_error("Unable to switch fake Intake status.");
    }
}

class Harness;
Harness* g_harness = nullptr;

class Harness {
public:
    Harness(Options options, Profile profile)
        : options_(std::move(options)), profile_(std::move(profile)), process_start_(Clock::now()) {}

    int Run(HINSTANCE instance) {
        fs::create_directories(options_.output);
        InitializeSdk();
        RegisterWindowClass(instance);
        CreateMainWindow(instance);
        const auto first_frame = Clock::now();
        first_frame_milliseconds_ = Microseconds(first_frame - process_start_) / 1000.0;

        sampling_.store(true);
        metrics_thread_ = std::thread([this] { MetricsLoop(); });
        worker_thread_ = std::thread([this] { WorkloadLoop(); });

        MSG message{};
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }

        if (worker_thread_.joinable()) worker_thread_.join();
        sampling_.store(false);
        if (metrics_thread_.joinable()) metrics_thread_.join();
        SampleProcess();
        final_telemetry_ = SnapshotTelemetry();
        ShutdownSdk();
        self_traffic_.StopAndExport();
        WriteRawFiles();
        token_leak_count_ = RedactCanaryFromTextArtifacts();
        WriteSummary();
        return failure_.empty() ? 0 : 4;
    }

    LRESULT HandleMessage(HWND window, UINT message, WPARAM w_param, LPARAM l_param) {
        if (message == kMutateMessage) {
            auto* request = reinterpret_cast<UiMutationRequest*>(l_param);
            RecordLatency("ui_queue", request->phase, request->queued);
            const auto started = Clock::now();
            if (!controls_.empty()) {
                const size_t index = static_cast<size_t>(request->sequence) % controls_.size();
                const std::wstring text = L"Node " + std::to_wstring(request->sequence);
                SetWindowTextW(controls_[index], text.c_str());
            }
            if (sdk_handle_ != nullptr) {
                sdk_.capture_replay_click(sdk_handle_, reinterpret_cast<uintptr_t>(window), "synthetic-node", 16, 16);
                sdk_.capture_replay_input(sdk_handle_, reinterpret_cast<uintptr_t>(window), "synthetic-node");
            }
            RecordLatency("ui_mutation", request->phase, started);
            return 0;
        }
        if (message == WM_CLOSE) {
            DestroyWindow(window);
            return 0;
        }
        if (message == WM_DESTROY) {
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(window, message, w_param, l_param);
    }

private:
    struct UiMutationRequest {
        int64_t sequence{};
        std::string phase;
        Clock::time_point queued;
    };

    void RegisterWindowClass(HINSTANCE instance) {
        WNDCLASSEXW window_class{};
        window_class.cbSize = sizeof(window_class);
        window_class.lpfnWndProc = WindowProcedure;
        window_class.hInstance = instance;
        window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        window_class.lpszClassName = L"GuanceNativePerformanceHarnessWindow";
        if (RegisterClassExW(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            throw std::runtime_error("RegisterClassExW failed.");
        }
    }

    void CreateMainWindow(HINSTANCE instance) {
        g_harness = this;
        window_ = CreateWindowExW(
            0, L"GuanceNativePerformanceHarnessWindow",
            L"Guance Windows native x64 performance harness",
            WS_OVERLAPPEDWINDOW, options_.headless ? -30000 : CW_USEDEFAULT,
            options_.headless ? -30000 : CW_USEDEFAULT,
            options_.headless ? 2 : 1280, options_.headless ? 2 : 800,
            nullptr, nullptr, instance, nullptr);
        if (window_ == nullptr) {
            throw std::runtime_error("CreateWindowExW failed.");
        }
        controls_.reserve(static_cast<size_t>(profile_.ui_node_count));
        constexpr int columns = 30;
        for (int index = 0; index < profile_.ui_node_count; ++index) {
            const int column = index % columns;
            const int row = index / columns;
            const std::wstring text = L"Node " + std::to_wstring(index);
            const HWND control = CreateWindowExW(
                0, L"STATIC", text.c_str(), WS_CHILD | WS_VISIBLE,
                column * 41, row * 18, 40, 17, window_, nullptr, instance, nullptr);
            if (control != nullptr) controls_.push_back(control);
        }
        ShowWindow(window_, options_.headless ? SW_HIDE : SW_SHOWNORMAL);
        UpdateWindow(window_);
        if (sdk_handle_ != nullptr) {
            sdk_.register_replay_window(sdk_handle_, reinterpret_cast<uintptr_t>(window_));
            sdk_.capture_replay_resize(
                sdk_handle_, reinterpret_cast<uintptr_t>(window_), "main-window", 1280, 800);
            sdk_.start_replay(sdk_handle_);
        }
    }

    static LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM w_param, LPARAM l_param) {
        return g_harness == nullptr
            ? DefWindowProcW(window, message, w_param, l_param)
            : g_harness->HandleMessage(window, message, w_param, l_param);
    }

    void InitializeSdk() {
        if (options_.mode == "disabled") return;
        sdk_.Load(options_.sdk_dll);
        self_traffic_.Start(options_.sdk_dll, options_.output);
        char* raw_token = nullptr;
        size_t token_length = 0;
        if (_dupenv_s(&raw_token, &token_length, "GUANCE_PERF_CLIENT_TOKEN") != 0 ||
            raw_token == nullptr || *raw_token == '\0') {
            std::free(raw_token);
            throw std::runtime_error("GUANCE_PERF_CLIENT_TOKEN must be set for SDK-enabled runs.");
        }
        canary_ = raw_token;
        std::free(raw_token);
        cache_path_ = (options_.output / "sdk-cache").u8string();
        fs::create_directories(fs::u8path(cache_path_));

        guance_sdk_config config{};
        sdk_.config_init(&config);
        config.dataway_url = options_.intake_url.c_str();
        config.client_token = canary_.c_str();
        config.rum_app_id = options_.rum_app_id.c_str();
        config.service_name = options_.service_name.c_str();
        config.env = options_.environment.c_str();
        config.version = options_.application_version.c_str();
        config.sample_rate = 1;
        config.session_error_sample_rate = 1;
        config.session_replay_enabled = 1;
        config.session_replay_sample_rate = 1;
        config.session_replay_on_error_sample_rate = 1;
        config.cache_path = cache_path_.c_str();
        config.max_cache_bytes = options_.cache_max_bytes;
        config.max_cache_files = 1024;
        config.max_batch_items = 50;
        config.max_batch_bytes = 512LL * 1024;
        config.max_upload_bytes_per_second = 256LL * 1024;
        config.upload_burst_bytes = 2LL * 1024 * 1024;
        config.max_upload_requests_per_second = 2;
        config.max_upload_batches_per_cycle = 4;
        config.compress_intake_requests = 1;
        config.flush_interval_ms = 1000;
        config.http_timeout_ms = options_.http_timeout_ms;
        config.enable_app_launch_tracking = 0;
        sdk_handle_ = sdk_.init(&config);
        if (sdk_handle_ == nullptr) {
            throw std::runtime_error("guance_sdk_init returned null.");
        }
        sdk_.add_global_context(sdk_handle_, "test_run_id", options_.run_id.c_str());
        sdk_.add_rum_context(sdk_handle_, "test_run_id", options_.run_id.c_str());
        sdk_.add_global_context(sdk_handle_, "workload_calibration", "unscaled_synthetic");
        const char* version = sdk_.get_version();
        sdk_version_ = version == nullptr ? "unknown" : version;

        guance_log_config log_config{};
        sdk_.log_config_init(&log_config);
        log_config.enable_custom_log = 1;
        log_config.enable_link_rum_data = 1;
        log_config.sample_rate = 1;
        if (!sdk_.log_configure(sdk_handle_, &log_config)) {
            throw std::runtime_error("guance_log_configure failed.");
        }
        guance_trace_config trace_config{};
        sdk_.trace_config_init(&trace_config);
        trace_config.enable_auto_trace = 1;
        trace_config.enable_link_rum_data = 1;
        trace_config.sample_rate = 1;
        trace_config.trace_type = GUANCE_TRACE_TRACEPARENT;
        if (!sdk_.trace_configure(sdk_handle_, &trace_config)) {
            throw std::runtime_error("guance_trace_configure failed.");
        }
        sdk_.start_view(sdk_handle_, "NativePerformanceHarness");
    }

    void ShutdownSdk() {
        if (sdk_handle_ == nullptr) return;
        if (!telemetry_stopped_) {
            sdk_.stop_replay(sdk_handle_);
            sdk_.stop_view(sdk_handle_);
        }
        sdk_.flush(sdk_handle_);
        sdk_.shutdown(sdk_handle_);
        sdk_handle_ = nullptr;
    }

    void DrainSdk() {
        if (sdk_handle_ == nullptr || options_.skip_final_flush) return;
        sdk_.stop_replay(sdk_handle_);
        sdk_.stop_view(sdk_handle_);
        telemetry_stopped_ = true;
        const auto deadline = Clock::now() + std::chrono::seconds(options_.flush_timeout_seconds);
        for (;;) {
            sdk_.flush(sdk_handle_);
            const Telemetry telemetry = SnapshotTelemetry();
            if (telemetry.cache_allocated_bytes == 0 && telemetry.cache_file_count == 0) {
                return;
            }
            if (Clock::now() >= deadline) {
                std::ostringstream message;
                message << "SDK flush did not drain within " << options_.flush_timeout_seconds
                        << " seconds; remaining cache bytes=" << telemetry.cache_allocated_bytes
                        << " files=" << telemetry.cache_file_count << '.';
                throw std::runtime_error(message.str());
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    void WorkloadLoop() noexcept {
        try {
            for (const Phase& phase : profile_.phases) {
                SetPhase(phase.name);
                if (!options_.skip_intake_control) {
                    SetIntakeStatus(options_.intake_url, phase.intake_status_code);
                }
                RunPhase(phase);
            }
            SetPhase("flush");
            self_traffic_.MarkDrain();
            DrainSdk();
            std::this_thread::sleep_for(std::chrono::milliseconds(options_.duration_scale < 0.1 ? 250 : 1500));
        } catch (const std::exception& exception) {
            failure_ = exception.what();
        } catch (...) {
            failure_ = "Unknown native workload failure.";
        }
        PostMessageW(window_, WM_CLOSE, 0, 0);
    }

    void RunPhase(const Phase& phase) {
        const double duration_seconds =
            (std::max)(0.1, phase.duration_seconds * options_.duration_scale);
        const auto started = Clock::now();
        const Generated targets{
            static_cast<int64_t>(std::floor(phase.actions_per_second * duration_seconds)),
            static_cast<int64_t>(std::floor(phase.logs_per_second * duration_seconds)),
            static_cast<int64_t>(std::floor(phase.resources_per_second * duration_seconds)),
            static_cast<int64_t>(std::floor(phase.errors_per_second * duration_seconds)),
            static_cast<int64_t>(std::floor(phase.long_tasks_per_second * duration_seconds)),
            static_cast<int64_t>(std::floor(phase.ui_mutations_per_second * duration_seconds)),
        };
        Generated emitted;

        const auto take = [](int64_t target, double progress, int64_t& emitted_count) {
            const int64_t cumulative = progress >= 1.0
                ? target
                : static_cast<int64_t>(std::floor(static_cast<double>(target) * progress));
            const int64_t pending = (std::max)(int64_t{0}, cumulative - emitted_count);
            emitted_count = cumulative;
            return static_cast<int>(pending);
        };

        for (int64_t tick = 1;; ++tick) {
            const double scheduled_elapsed =
                (std::min)(duration_seconds, static_cast<double>(tick) / 10.0);
            const auto scheduled = started + std::chrono::duration_cast<Clock::duration>(
                std::chrono::duration<double>(scheduled_elapsed));
            std::this_thread::sleep_until(scheduled);
            const double progress = scheduled_elapsed / duration_seconds;

            GenerateActions(phase, take(targets.actions, progress, emitted.actions));
            GenerateLogs(phase, take(targets.logs, progress, emitted.logs));
            GenerateResources(phase, take(targets.resources, progress, emitted.resources));
            GenerateErrors(phase, take(targets.errors, progress, emitted.errors));
            GenerateLongTasks(phase, take(targets.long_tasks, progress, emitted.long_tasks));
            GenerateUi(phase, take(targets.ui_mutations, progress, emitted.ui_mutations));

            if (scheduled_elapsed >= duration_seconds) {
                break;
            }
        }
    }

    template <typename TAction>
    void Measure(const char* operation, const std::string& phase, TAction action) {
        const auto started = Clock::now();
        action();
        RecordLatency(operation, phase, started);
    }

    void GenerateActions(const Phase& phase, int count) {
        for (int index = 0; index < count; ++index) {
            const auto sequence = ++sequence_;
            Measure("add_action", phase.name, [&] {
                if (sdk_handle_ != nullptr) {
                    const std::string name = "Synthetic action " + std::to_string(sequence % 32);
                    sdk_.add_action(sdk_handle_, name.c_str(), "performance", 2'000'000);
                }
            });
        }
        generated_.actions += count;
    }

    void GenerateLogs(const Phase& phase, int count) {
        for (int index = 0; index < count; ++index) {
            const auto sequence = ++sequence_;
            std::vector<std::string> keys;
            std::vector<std::string> values;
            std::vector<guance_log_property> properties;
            keys.reserve(static_cast<size_t>(profile_.field_count));
            values.reserve(static_cast<size_t>(profile_.field_count));
            properties.reserve(static_cast<size_t>(profile_.field_count));
            for (int field = 0; field < profile_.field_count; ++field) {
                keys.push_back("synthetic_field_" + std::to_string(field));
                std::string value = "field-" + std::to_string(field) + "-" + std::to_string(sequence) + "-";
                value.resize((std::max)(value.size(), static_cast<size_t>(profile_.field_value_length)), 'x');
                values.push_back(std::move(value));
            }
            for (int field = 0; field < profile_.field_count; ++field) {
                properties.push_back({keys[static_cast<size_t>(field)].c_str(), values[static_cast<size_t>(field)].c_str()});
            }
            const std::string content = "Synthetic performance log " + std::to_string(sequence);
            Measure("add_log", phase.name, [&] {
                if (sdk_handle_ != nullptr) {
                    sdk_.log_add(sdk_handle_, content.c_str(), "info", properties.data(),
                        static_cast<uint32_t>(properties.size()));
                }
            });
        }
        generated_.logs += count;
    }

    void GenerateResources(const Phase& phase, int count) {
        for (int index = 0; index < count; ++index) {
            const auto sequence = ++sequence_;
            const std::string url = "https://synthetic.invalid/resource/" + std::to_string(sequence);
            Measure("trace_context", phase.name, [&] {
                if (sdk_handle_ != nullptr) {
                    guance_trace_context context{};
                    sdk_.trace_context_init(&context);
                    sdk_.trace_create_context(sdk_handle_, url.c_str(), "GET", &context);
                }
            });
            Measure("manual_resource", phase.name, [&] {
                if (sdk_handle_ != nullptr) {
                    const char* resource = sdk_.start_resource(sdk_handle_, url.c_str(), "GET");
                    if (resource != nullptr && *resource != '\0') {
                        sdk_.stop_resource(sdk_handle_, resource, 200, 4096);
                    }
                }
            });
        }
        generated_.resources += count;
    }

    void GenerateErrors(const Phase& phase, int count) {
        for (int index = 0; index < count; ++index) {
            const auto sequence = ++sequence_;
            const std::string message = "Synthetic performance error " + std::to_string(sequence);
            Measure("add_error", phase.name, [&] {
                if (sdk_handle_ != nullptr) {
                    sdk_.add_error(sdk_handle_, "synthetic stack", message.c_str(),
                        "SyntheticPerformanceError", "performance_harness");
                }
            });
        }
        generated_.errors += count;
    }

    void GenerateLongTasks(const Phase& phase, int count) {
        for (int index = 0; index < count; ++index) {
            const auto sequence = ++sequence_;
            Measure("add_long_task", phase.name, [&] {
                if (sdk_handle_ != nullptr) {
                    sdk_.add_long_task(sdk_handle_, (75 + sequence % 25) * 1'000'000, "synthetic stack");
                }
            });
        }
        generated_.long_tasks += count;
    }

    void GenerateUi(const Phase& phase, int count) {
        for (int index = 0; index < count; ++index) {
            UiMutationRequest request{++sequence_, phase.name, Clock::now()};
            SendMessageW(window_, kMutateMessage, 0, reinterpret_cast<LPARAM>(&request));
        }
        generated_.ui_mutations += count;
    }

    void SetPhase(const std::string& phase) {
        std::lock_guard<std::mutex> lock(phase_mutex_);
        phase_ = phase;
    }

    std::string GetPhase() const {
        std::lock_guard<std::mutex> lock(phase_mutex_);
        return phase_;
    }

    void RecordLatency(const std::string& operation, const std::string& phase, Clock::time_point started) {
        std::lock_guard<std::mutex> lock(latency_mutex_);
        latency_.push_back({Seconds(Clock::now() - process_start_), phase, operation,
            Microseconds(Clock::now() - started)});
    }

    Telemetry SnapshotTelemetry() const {
        Telemetry result;
        if (sdk_handle_ == nullptr) return result;
        guance_sdk_diagnostics rum{};
        if (sdk_.get_diagnostics(sdk_handle_, &rum)) {
            result.rum_enqueued = rum.rum_events_enqueued;
            result.rum_upload_success = rum.rum_upload_success_count;
            result.rum_upload_retry = rum.rum_upload_retry_count;
            result.rum_upload_terminal_failure = rum.rum_upload_terminal_failure_count;
            result.replay_upload_success = rum.replay_upload_success_count;
            result.replay_upload_retry = rum.replay_upload_retry_count;
            result.replay_upload_terminal_failure = rum.replay_upload_terminal_failure_count;
            result.cache_allocated_bytes = rum.cache_allocated_bytes;
            result.cache_file_count = rum.cache_file_count;
        }
        guance_log_diagnostics logs{};
        sdk_.log_diagnostics_init(&logs);
        if (sdk_.log_get_diagnostics(sdk_handle_, &logs)) {
            result.logs_enqueued = logs.logs_enqueued;
            result.logs_dropped = logs.logs_dropped;
            result.log_upload_success = logs.upload_success_count;
            result.log_upload_retry = logs.upload_retry_count;
            result.log_upload_terminal_failure = logs.upload_terminal_failure_count;
        }
        return result;
    }

    void MetricsLoop() {
        SampleProcess();
        while (sampling_.load()) {
            for (int slice = 0; slice < 10 && sampling_.load(); ++slice) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            if (sampling_.load()) SampleProcess();
        }
    }

    void SampleProcess() {
        const HANDLE process = GetCurrentProcess();
        FILETIME creation{}, exit{}, kernel{}, user{};
        GetProcessTimes(process, &creation, &exit, &kernel, &user);
        const uint64_t cpu = FileTimeValue(kernel) + FileTimeValue(user);
        const auto wall_now = Clock::now();
        double one_core = 0;
        if (previous_wall_ != Clock::time_point{}) {
            const double wall_100ns = Seconds(wall_now - previous_wall_) * 10'000'000.0;
            one_core = wall_100ns <= 0 ? 0 : static_cast<double>(cpu - previous_cpu_) / wall_100ns * 100.0;
        }
        previous_wall_ = wall_now;
        previous_cpu_ = cpu;
        PROCESS_MEMORY_COUNTERS_EX memory{};
        memory.cb = sizeof(memory);
        GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory));
        DWORD handles = 0;
        GetProcessHandleCount(process, &handles);
        SYSTEM_INFO system_info{};
        GetSystemInfo(&system_info);
        ProcessSample sample;
        sample.elapsed_seconds = Seconds(wall_now - process_start_);
        sample.phase = GetPhase();
        sample.cpu_one_core_percent = one_core;
        sample.cpu_machine_percent = one_core / (std::max)(1UL, system_info.dwNumberOfProcessors);
        sample.private_bytes = static_cast<uint64_t>(memory.PrivateUsage);
        sample.working_set_bytes = static_cast<uint64_t>(memory.WorkingSetSize);
        sample.thread_count = CurrentProcessThreadCount();
        sample.handle_count = handles;
        sample.telemetry = SnapshotTelemetry();
        std::lock_guard<std::mutex> lock(metrics_mutex_);
        metrics_.push_back(std::move(sample));
    }

    void WriteRawFiles() {
        {
            std::ofstream writer(options_.output / "api-and-ui-latency.csv", std::ios::binary);
            writer << "elapsed_seconds,phase,operation,microseconds\n";
            std::lock_guard<std::mutex> lock(latency_mutex_);
            for (const auto& item : latency_) {
                writer << std::fixed << std::setprecision(6) << item.elapsed_seconds << ','
                       << Csv(item.phase) << ',' << Csv(item.operation) << ','
                       << std::setprecision(3) << item.microseconds << '\n';
            }
        }
        {
            std::ofstream writer(options_.output / "process-timeseries.csv", std::ios::binary);
            writer << "elapsed_seconds,phase,cpu_one_core_percent,cpu_machine_percent,private_bytes,working_set_bytes,thread_count,handle_count,rum_enqueued,rum_upload_success,rum_upload_retry,rum_upload_terminal_failure,replay_upload_success,replay_upload_retry,replay_upload_terminal_failure,logs_enqueued,logs_dropped,log_upload_success,log_upload_retry,log_upload_terminal_failure,cache_allocated_bytes,cache_file_count,token_leak_count\n";
            std::lock_guard<std::mutex> lock(metrics_mutex_);
            for (const auto& item : metrics_) {
                const auto& telemetry = item.telemetry;
                writer << std::fixed << std::setprecision(6) << item.elapsed_seconds << ','
                       << Csv(item.phase) << ',' << std::setprecision(3)
                       << item.cpu_one_core_percent << ',' << item.cpu_machine_percent << ','
                       << item.private_bytes << ',' << item.working_set_bytes << ','
                       << item.thread_count << ',' << item.handle_count << ','
                       << telemetry.rum_enqueued << ',' << telemetry.rum_upload_success << ','
                       << telemetry.rum_upload_retry << ',' << telemetry.rum_upload_terminal_failure << ','
                       << telemetry.replay_upload_success << ',' << telemetry.replay_upload_retry << ','
                       << telemetry.replay_upload_terminal_failure << ',' << telemetry.logs_enqueued << ','
                       << telemetry.logs_dropped << ',' << telemetry.log_upload_success << ','
                       << telemetry.log_upload_retry << ',' << telemetry.log_upload_terminal_failure << ','
                       << telemetry.cache_allocated_bytes << ',' << telemetry.cache_file_count << ",0\n";
            }
        }
    }

    int RedactCanaryFromTextArtifacts() const {
        if (canary_.empty()) return 0;
        int matches = 0;
        for (const auto& entry : fs::directory_iterator(options_.output)) {
            if (!entry.is_regular_file()) continue;
            const auto extension = entry.path().extension().string();
            if (extension != ".csv" && extension != ".json" && extension != ".txt") continue;
            std::string text = ReadText(entry.path());
            size_t position = 0;
            bool changed = false;
            while ((position = text.find(canary_, position)) != std::string::npos) {
                text.replace(position, canary_.size(), "[REDACTED]");
                position += 10;
                ++matches;
                changed = true;
            }
            if (changed) {
                std::ofstream writer(entry.path(), std::ios::binary | std::ios::trunc);
                writer << text;
            }
        }
        return matches;
    }

    void WriteSummary() const {
        ProcessSample final_process;
        {
            std::lock_guard<std::mutex> lock(metrics_mutex_);
            if (!metrics_.empty()) final_process = metrics_.back();
        }
        std::ofstream writer(options_.output / "summary.json", std::ios::binary);
        writer << std::fixed << std::setprecision(3);
        writer << "{\n"
               << "  \"runId\": \"" << JsonEscape(options_.run_id) << "\",\n"
               << "  \"host\": \"native-win32\",\n"
               << "  \"mode\": \"" << JsonEscape(options_.mode) << "\",\n"
               << "  \"sdkVersion\": \"" << JsonEscape(sdk_version_) << "\",\n"
               << "  \"profileName\": \"" << JsonEscape(profile_.name) << "\",\n"
               << "  \"calibration\": \"" << JsonEscape(profile_.calibration) << "\",\n"
               << "  \"architecture\": \"X64\",\n"
               << "  \"durationScale\": " << options_.duration_scale << ",\n"
               << "  \"startupToFirstFrameMilliseconds\": " << first_frame_milliseconds_ << ",\n"
               << "  \"headless\": " << (options_.headless ? "true" : "false") << ",\n"
               << "  \"tokenLeakCount\": " << token_leak_count_ << ",\n"
               << "  \"generated\": {\"actions\": " << generated_.actions
               << ", \"logs\": " << generated_.logs << ", \"resources\": " << generated_.resources
               << ", \"errors\": " << generated_.errors << ", \"longTasks\": " << generated_.long_tasks
               << ", \"uiMutations\": " << generated_.ui_mutations << "},\n"
               << "  \"finalTelemetry\": {\"rumEnqueued\": " << final_telemetry_.rum_enqueued
               << ", \"rumUploadSuccess\": " << final_telemetry_.rum_upload_success
               << ", \"rumUploadRetry\": " << final_telemetry_.rum_upload_retry
               << ", \"rumUploadTerminalFailure\": " << final_telemetry_.rum_upload_terminal_failure
               << ", \"replayUploadSuccess\": " << final_telemetry_.replay_upload_success
               << ", \"replayUploadRetry\": " << final_telemetry_.replay_upload_retry
               << ", \"replayUploadTerminalFailure\": " << final_telemetry_.replay_upload_terminal_failure
               << ", \"logsEnqueued\": " << final_telemetry_.logs_enqueued
               << ", \"logsDropped\": " << final_telemetry_.logs_dropped
               << ", \"logUploadSuccess\": " << final_telemetry_.log_upload_success
               << ", \"logUploadRetry\": " << final_telemetry_.log_upload_retry
               << ", \"logUploadTerminalFailure\": " << final_telemetry_.log_upload_terminal_failure
               << ", \"cacheAllocatedBytes\": " << final_telemetry_.cache_allocated_bytes
               << ", \"cacheFileCount\": " << final_telemetry_.cache_file_count << "},\n"
               << "  \"finalProcessMetric\": {\"privateBytes\": " << final_process.private_bytes
               << ", \"workingSetBytes\": " << final_process.working_set_bytes
               << ", \"threadCount\": " << final_process.thread_count
               << ", \"handleCount\": " << final_process.handle_count << "},\n"
               << "  \"failure\": ";
        if (failure_.empty()) writer << "null\n";
        else writer << "\"" << JsonEscape(failure_) << "\"\n";
        writer << "}\n";
    }

    Options options_;
    Profile profile_;
    SdkApi sdk_;
    SelfTrafficSession self_traffic_;
    guance_sdk_handle sdk_handle_{};
    std::string canary_;
    std::string cache_path_;
    std::string sdk_version_ = "disabled";
    bool telemetry_stopped_ = false;
    HWND window_{};
    std::vector<HWND> controls_;
    Clock::time_point process_start_;
    Clock::time_point previous_wall_{};
    uint64_t previous_cpu_{};
    double first_frame_milliseconds_{};
    std::atomic<bool> sampling_{false};
    std::thread metrics_thread_;
    std::thread worker_thread_;
    mutable std::mutex phase_mutex_;
    std::string phase_ = "startup";
    mutable std::mutex latency_mutex_;
    std::vector<LatencySample> latency_;
    mutable std::mutex metrics_mutex_;
    std::vector<ProcessSample> metrics_;
    std::atomic<int64_t> sequence_{};
    Generated generated_;
    Telemetry final_telemetry_;
    int token_leak_count_{};
    std::string failure_;
};

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    try {
        int argc = 0;
        wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argv == nullptr) return 2;
        Options options = ParseOptions(argc, argv);
        LocalFree(argv);
        Profile profile = LoadProfile(options.profile);
        Harness harness(std::move(options), std::move(profile));
        return harness.Run(instance);
    } catch (const std::exception& exception) {
        MessageBoxA(nullptr, exception.what(), "Native performance harness failed", MB_OK | MB_ICONERROR);
        return 2;
    }
}
