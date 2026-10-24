#pragma once

#include "guance_sdk.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

// Private, same-version C ABI between the base DLL and optional Replay DLL.
// No C++ containers, allocators, or exceptions cross this boundary.
namespace guance::rum {

struct Config;

constexpr uint32_t kReplayModuleAbi = 2;

struct ReplayModuleConfig {
    uint32_t size;
    uint32_t abi_version;
    const char* sdk_version;
    const char* session_id;
    const char* dataway_url;
    const char* datakit_url;
    const char* client_token;
    const char* app_id;
    const char* service;
    const char* env;
    const char* version;
    const char* cache_root;
    const char* cache_scope;
    const char* proxy_url;
    double sample_rate;
    double on_error_sample_rate;
    int segment_record_limit;
    int64_t segment_bytes_limit;
    int64_t max_cache_bytes;
    int max_cache_files;
    int64_t max_cache_age_seconds;
    int http_timeout_ms;
    int flush_interval_ms;
    int compress_intake_requests;
    int debug;
};

struct ReplayModuleHost {
    uint32_t size;
    uint32_t abi_version;
    void* context;
    void (*wake_upload)(void* context);
    int (*reserve_upload)(void* context, int64_t bytes, int64_t* retry_after_ms);
    int (*reserve_cache)(void*, const char*, int64_t, int32_t, int);
    void (*move_cache)(void*, const char*, const char*);
    void (*release_cache)(void*, const char*);
};

struct ReplayModuleState {
    uint32_t size;
    int sampled;
    int error_sampled;
    int recording;
    int64_t upload_success_count;
    int64_t upload_retry_count;
    int64_t upload_terminal_failure_count;
    int64_t last_upload_status_code;
    int64_t last_upload_error_code;
    int64_t last_upload_latency_ms;
};

struct ReplayModuleApi {
    uint32_t size;
    uint32_t abi_version;
    const char* sdk_version;
    void* (*create)(const ReplayModuleConfig*, const ReplayModuleHost*);
    void (*destroy)(void*);
    void (*start)(void*);
    void (*stop)(void*);
    void (*start_view)(void*, const char*);
    void (*stop_view)(void*);
    void (*notify_error)(void*);
    void (*register_window)(void*, uintptr_t);
    void (*capture_click)(void*, uintptr_t, const char*, double, double);
    void (*capture_input)(void*, uintptr_t, const char*);
    void (*capture_resize)(void*, uintptr_t, const char*, double, double);
    int (*capture_browser_record)(void*, const char*, const char*, const char*, std::size_t, int64_t, int);
    void (*set_text_privacy)(void*, uintptr_t, guance_rum_session_replay_text_privacy);
    void (*set_touch_privacy)(void*, uintptr_t, guance_rum_session_replay_touch_privacy);
    void (*set_hidden)(void*, uintptr_t, int);
    void (*flush_pending)(void*);
    // 0 = no batch, 1 = consumed, 2 = retry later. retry_after_ms is relative.
    int (*upload_one)(void*, int64_t* retry_after_ms);
    void (*state)(void*, ReplayModuleState*);
    int (*capture_framework_record)(void*, const char*, const char*, const char*, std::size_t, int64_t, int, const char*);
};

using GetReplayModuleApi = const ReplayModuleApi* (*)();

class ReplayBridge {
public:
    ReplayBridge(
        const Config& config,
        const std::string& session_id,
        const std::string& cache_root,
        const std::string& cache_scope,
        ReplayModuleHost host);
    ~ReplayBridge();
    ReplayBridge(const ReplayBridge&) = delete;
    ReplayBridge& operator=(const ReplayBridge&) = delete;

    bool available() const noexcept { return instance_ != nullptr; }
    void start();
    void stop();
    void start_view(const std::string& view_id);
    void stop_view();
    void notify_error();
    void register_window(uintptr_t hwnd);
    void capture_click(uintptr_t hwnd, const char* target, double x, double y);
    void capture_input(uintptr_t hwnd, const char* target);
    void capture_resize(uintptr_t hwnd, const char* target, double width, double height);
    bool capture_browser_record(const char* session_id, const char* view_id, const char* json, std::size_t length, int64_t timestamp_ms, bool full);
    bool capture_framework_record(const char* source, const char* view_id, const char* json, std::size_t length, int64_t timestamp_ms, bool full, const char* coalesce_key);
    void set_text_privacy(uintptr_t hwnd, guance_rum_session_replay_text_privacy privacy);
    void set_touch_privacy(uintptr_t hwnd, guance_rum_session_replay_touch_privacy privacy);
    void set_hidden(uintptr_t hwnd, bool hidden);
    void flush_pending();
    int upload_one(int64_t* retry_after_ms);
    ReplayModuleState state() const;

private:
    void* library_ = nullptr;
    const ReplayModuleApi* api_ = nullptr;
    void* instance_ = nullptr;
};

} // namespace guance::rum
