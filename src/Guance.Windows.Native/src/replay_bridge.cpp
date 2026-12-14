#include "replay_module.h"

#include "rum_core.h"
#include "sdk_version.h"

#include <cstring>
#include <iostream>
#include <stdexcept>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace guance::rum {

namespace {
#if defined(_WIN32)
std::wstring replay_library_path() {
    HMODULE base = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&replay_library_path), &base)) {
        return {};
    }
    std::wstring path(32768, L'\0');
    const auto length = GetModuleFileNameW(base, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length == path.size()) return {};
    path.resize(length);
    const auto separator = path.find_last_of(L"\\/");
    if (separator == std::wstring::npos) return {};
    return path.substr(0, separator + 1) + L"guance_windows_replay.dll";
}
#endif
} // namespace

ReplayBridge::ReplayBridge(
    const Config& config,
    const std::string& session_id,
    const std::string& cache_root,
    const std::string& cache_scope,
    ReplayModuleHost host) {
    if (!config.session_replay_enabled) return;
#if defined(_WIN32)
    const auto path = replay_library_path();
    if (path.empty()) return;
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES &&
        GetLastError() == ERROR_FILE_NOT_FOUND) {
        std::cerr << "[Guance.RUM.Native.SessionReplay] enabled but optional Replay DLL is missing"
                  << std::endl;
        return;
    }
    auto library = LoadLibraryExW(
        path.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (library == nullptr) {
        std::cerr << "[Guance.RUM.Native.SessionReplay] Replay DLL could not be loaded (Windows error "
                  << GetLastError() << ")" << std::endl;
        return;
    }
    library_ = library;
    const auto entry = reinterpret_cast<GetReplayModuleApi>(
        GetProcAddress(library, "guance_replay_get_api"));
    if (entry == nullptr) {
        std::cerr << "[Guance.RUM.Native.SessionReplay] Replay DLL bridge entry is missing" << std::endl;
        return;
    }
    api_ = entry();
    if (api_ == nullptr || api_->size < sizeof(ReplayModuleApi) ||
        api_->abi_version != kReplayModuleAbi || api_->sdk_version == nullptr ||
        std::strcmp(api_->sdk_version, GUANCE_WINDOWS_NATIVE_SDK_VERSION) != 0) {
        std::cerr << "[Guance.RUM.Native.SessionReplay] Replay DLL version or ABI mismatch" << std::endl;
        api_ = nullptr;
        return;
    }
    const ReplayModuleConfig module_config{
        sizeof(ReplayModuleConfig), kReplayModuleAbi, GUANCE_WINDOWS_NATIVE_SDK_VERSION,
        session_id.c_str(), config.dataway_url.c_str(), config.datakit_url.c_str(),
        config.client_token.c_str(), config.rum_app_id.c_str(), config.service_name.c_str(),
        config.env.c_str(), config.version.c_str(), cache_root.c_str(), cache_scope.c_str(),
        config.proxy_url.c_str(), config.session_replay_sample_rate,
        config.session_replay_on_error_sample_rate, config.session_replay_segment_record_limit,
        config.session_replay_segment_bytes_limit, config.max_cache_bytes,
        config.max_cache_files, config.max_cache_age_seconds, config.http_timeout_ms,
        config.flush_interval_ms, config.compress_intake_requests ? 1 : 0, config.debug ? 1 : 0};
    try {
        instance_ = api_->create(&module_config, &host);
    } catch (...) {
        instance_ = nullptr;
    }
    if (instance_ == nullptr) {
        std::cerr << "[Guance.RUM.Native.SessionReplay] Replay DLL initialization failed" << std::endl;
    }
#else
    (void)session_id;
    (void)cache_root;
    (void)cache_scope;
    (void)host;
    std::cerr << "[Guance.RUM.Native.SessionReplay] optional Replay DLL is unavailable on this platform" << std::endl;
#endif
}

ReplayBridge::~ReplayBridge() {
    if (instance_ != nullptr) api_->destroy(instance_);
#if defined(_WIN32)
    if (library_ != nullptr) FreeLibrary(static_cast<HMODULE>(library_));
#endif
}

void ReplayBridge::start() { if (instance_) api_->start(instance_); }
void ReplayBridge::stop() { if (instance_) api_->stop(instance_); }
void ReplayBridge::start_view(const std::string& id) { if (instance_) api_->start_view(instance_, id.c_str()); }
void ReplayBridge::stop_view() { if (instance_) api_->stop_view(instance_); }
void ReplayBridge::notify_error() { if (instance_) api_->notify_error(instance_); }
void ReplayBridge::register_window(uintptr_t hwnd) { if (instance_) api_->register_window(instance_, hwnd); }
void ReplayBridge::capture_click(uintptr_t hwnd, const char* target, double x, double y) { if (instance_) api_->capture_click(instance_, hwnd, target, x, y); }
void ReplayBridge::capture_input(uintptr_t hwnd, const char* target) { if (instance_) api_->capture_input(instance_, hwnd, target); }
void ReplayBridge::capture_resize(uintptr_t hwnd, const char* target, double width, double height) { if (instance_) api_->capture_resize(instance_, hwnd, target, width, height); }
bool ReplayBridge::capture_browser_record(const char* session_id, const char* view_id, const char* json, std::size_t length, int64_t timestamp_ms, bool full) {
    return instance_ && api_->capture_browser_record(instance_, session_id, view_id, json, length, timestamp_ms, full ? 1 : 0) != 0;
}
bool ReplayBridge::capture_framework_record(const char* source, const char* view_id, const char* json, std::size_t length, int64_t timestamp_ms, bool full, const char* coalesce_key) {
    return instance_ && api_->capture_framework_record(instance_, source, view_id, json, length, timestamp_ms, full ? 1 : 0, coalesce_key) != 0;
}
void ReplayBridge::set_text_privacy(uintptr_t hwnd, guance_rum_session_replay_text_privacy privacy) { if (instance_) api_->set_text_privacy(instance_, hwnd, privacy); }
void ReplayBridge::set_touch_privacy(uintptr_t hwnd, guance_rum_session_replay_touch_privacy privacy) { if (instance_) api_->set_touch_privacy(instance_, hwnd, privacy); }
void ReplayBridge::set_hidden(uintptr_t hwnd, bool hidden) { if (instance_) api_->set_hidden(instance_, hwnd, hidden ? 1 : 0); }
void ReplayBridge::flush_pending() { if (instance_) api_->flush_pending(instance_); }
int ReplayBridge::upload_one(int64_t* retry_after_ms) { return instance_ ? api_->upload_one(instance_, retry_after_ms) : 0; }
ReplayModuleState ReplayBridge::state() const {
    ReplayModuleState state{};
    state.size = sizeof(state);
    if (instance_) api_->state(instance_, &state);
    return state;
}

} // namespace guance::rum
