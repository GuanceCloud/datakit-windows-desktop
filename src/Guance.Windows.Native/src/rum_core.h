#pragma once

#include "guance_sdk.h"
#include "async_persistence.h"
#include "crash_envelope.h"
#include "data_modifier.h"
#include "hang_state_machine.h"
#include "line_protocol.h"
#include "queue_store.h"
#include "resource_collection.h"
#include "trace_context.h"

#include <atomic>
#include <array>
#include <chrono>
#include <condition_variable>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace guance::rum {

class NativeMonitoring;
class ApplicationLaunchMonitor;
class ReplayBridge;
struct ApplicationLaunchDecision;

struct Config {
    std::string dataway_url;
    std::string datakit_url;
    std::string client_token;
    std::string rum_app_id;
    std::string service_name = "df_rum_windows_native";
    std::string env = "prod";
    std::string version;
    double sample_rate = 1.0;
    double session_error_sample_rate = 0.0;
    bool session_replay_enabled = false;
    double session_replay_sample_rate = 1.0;
    double session_replay_on_error_sample_rate = 0.0;
    bool debug = false;
    std::string cache_path;
    int64_t max_cache_bytes = 128LL * 1024 * 1024;
    int max_cache_files = 1024;
    int64_t max_cache_age_seconds = 7LL * 24 * 60 * 60;
    int max_batch_items = 50;
    int64_t max_batch_bytes = 512LL * 1024;
    int64_t max_upload_bytes_per_second = 256LL * 1024;
    int64_t upload_burst_bytes = 2LL * 1024 * 1024;
    double max_upload_requests_per_second = 2.0;
    int max_upload_batches_per_cycle = 4;
    int http_timeout_ms = 10000;
    std::string proxy_url;
    int session_replay_segment_record_limit = 500;
    int64_t session_replay_segment_bytes_limit = 1024 * 1024;
    bool compress_intake_requests = true;
    int flush_interval_ms = 15000;
    bool enable_app_launch_tracking = true;
};

struct NativeDiagnostics {
    std::size_t active_resource_count = 0;
    std::size_t active_resource_peak_count = 0;
    uint64_t resource_capacity_eviction_count = 0;
    int64_t rum_events_enqueued = 0;
    int64_t rum_upload_success_count = 0;
    int64_t rum_upload_retry_count = 0;
    int64_t rum_upload_terminal_failure_count = 0;
    int64_t replay_upload_success_count = 0;
    int64_t replay_upload_retry_count = 0;
    int64_t replay_upload_terminal_failure_count = 0;
    int64_t last_rum_upload_status_code = 0;
    int64_t last_replay_upload_status_code = 0;
    int64_t last_rum_upload_error_code = 0;
    int64_t last_replay_upload_error_code = 0;
    int64_t last_rum_upload_latency_ms = 0;
    int64_t last_replay_upload_latency_ms = 0;
    int64_t cache_allocated_bytes = 0;
    int cache_file_count = 0;
    bool session_sampled = false;
    bool session_error_sampled = false;
    bool session_replay_sampled = false;
    bool session_replay_error_sampled = false;
};

struct LogConfig {
    bool enable_custom_log = false;
    bool enable_link_rum_data = false;
    double sample_rate = 1.0;
    uint32_t level_filter_mask = 0;
    Tags global_context;
    guance_log_discard_strategy discard_strategy = GUANCE_LOG_DISCARD_NEW;
};

struct NativeLogDiagnostics {
    int64_t logs_enqueued = 0;
    int64_t logs_dropped = 0;
    int64_t upload_success_count = 0;
    int64_t upload_retry_count = 0;
    int64_t upload_terminal_failure_count = 0;
    int64_t last_upload_status_code = 0;
    int64_t last_upload_error_code = 0;
    int64_t last_upload_latency_ms = 0;
};

class RumCore {
public:
    explicit RumCore(Config config);
    ~RumCore();
    void flush();
    void shutdown();
    NativeDiagnostics diagnostics() const;
    NativeLogDiagnostics log_diagnostics() const;
    bool write_line(const char* line, std::size_t length, const char* webview_url = nullptr, bool use_current_view = false);
    void set_electron_sdk_version(std::string version);
    void set_user(const char* id, const char* name, const char* email);
    void clear_user();
    void add_global_context(const char* key, const char* value);
    void add_rum_context(const char* key, const char* value);
    void start_view(const char* name);
    void stop_view();
    void add_action(const char* name, const char* type, int64_t duration_ns);
    void add_launch_action(
        const guance_rum_launch& launch,
        const char* view_id = nullptr,
        const char* view_name = nullptr,
        const char* view_referrer = nullptr);
    std::string start_action(const char* name, const char* type, bool need_wait = false);
    void stop_action(const char* action_id);
    std::string start_resource(const char* url, const char* method);
    std::string start_auto_resource(const char* url, const char* method);
    std::shared_ptr<const std::string> start_resource_id(const char* url, const char* method, bool automatic);
    void stop_resource(const char* resource_id, int status_code, int64_t response_size);
    void stop_resource_ext(const char* resource_id, int status_code, int64_t response_size, int64_t request_size, const char* resource_type, const char* trace_id, const char* span_id, const char* http_protocol, const char* request_header = nullptr, const char* response_header = nullptr);
    bool configure_resource_collection(const guance_rum_resource_collection_config& config);
    bool configure_data_modifiers(const guance_data_modifier_config& config);
    bool configure_trace(const guance_trace_config& config);
    bool configure_trace(const guance_trace_config_v2& config);
    bool configure_logging(const guance_log_config& config);
    bool configure_logging(const guance_log_config_v2& config);
    bool add_log(
        const char* content,
        const char* status,
        const guance_log_property* properties,
        uint32_t property_count,
        const std::string& web_sdk_version = {});
    std::optional<TraceContext> create_trace_context(
        const char* url,
        const char* method) const;
    void add_error(const char* stack, const char* message, const char* error_type, const char* source);
    void add_long_task(int64_t duration_ns, const char* stack);
    void start_session_replay();
    void stop_session_replay();
    void register_replay_window(uintptr_t hwnd);
    void capture_replay_click(uintptr_t hwnd, const char* target, double x, double y);
    void capture_replay_input(uintptr_t hwnd, const char* target);
    void capture_replay_resize(uintptr_t hwnd, const char* target, double width, double height);
    bool capture_browser_replay_record(
        const char* session_id,
        const char* view_id,
        const char* record_json,
        std::size_t record_json_length,
        int64_t timestamp_ms,
        bool is_full_snapshot);
    bool capture_framework_replay_record(
        const char* source,
        const char* view_id,
        const char* record_json,
        std::size_t record_json_length,
        int64_t timestamp_ms,
        bool is_full_snapshot,
        const char* coalesce_key);
    void set_session_replay_text_privacy(uintptr_t hwnd, guance_rum_session_replay_text_privacy privacy);
    void set_session_replay_touch_privacy(uintptr_t hwnd, guance_rum_session_replay_touch_privacy privacy);
    void set_session_replay_hidden(uintptr_t hwnd, bool hidden);
    bool session_replay_available() const;
    bool enable_native_monitoring(const guance_sdk_native_monitoring_config& config);
    void disable_native_monitoring();
    void disable_automatic_app_launch();
    void add_ui_hang_event(const HangEvent& event, const std::string& stack);
    bool add_recovered_crash(
        const CrashEnvelope& envelope,
        const std::filesystem::path& minidump_path);
    std::filesystem::path default_native_crash_path() const;
    void log_native_monitoring(const std::string& message) const;

private:
    void add_launch_action_impl(
        const guance_rum_launch& launch,
        const char* view_id,
        const char* view_name,
        const char* view_referrer,
        bool automatic);
    void add_automatic_launch_action(const ApplicationLaunchDecision& launch);

    struct View {
        std::string id;
        std::string name;
        std::string referrer;
        int64_t started_ns = 0;
        int64_t started_monotonic_ns = 0;
        int action_count = 0;
        int resource_count = 0;
        int error_count = 0;
        int long_task_count = 0;
        int64_t last_updated_monotonic_ns = 0;
        int64_t last_update_ns = 0;
    };

    struct Resource {
        std::shared_ptr<const std::string> id;
        std::string url;
        std::string method;
        std::string view_id;
        std::string view_name;
        std::string action_id;
        std::string action_name;
        int64_t started_ns = 0;
        int64_t started_monotonic_ns = 0;
    };

    struct Action {
        std::string id;
        std::string name;
        std::string type;
        std::string view_id;
        std::string view_name;
        std::string view_referrer;
        int64_t started_ns = 0;
        int64_t started_monotonic_ns = 0;
        bool need_wait = false;
        int resource_count = 0;
        int error_count = 0;
        int long_task_count = 0;
        Fields fields;
    };

    struct UploadBudgetDecision {
        bool allowed = false;
        std::chrono::steady_clock::time_point retry_at{};
    };

    // Caller holds mutex_. Copy all mutable context into the event before releasing it.
    RumEvent base_event_locked(const std::string& measurement, int64_t timestamp_ns);
    void apply_sdk_package_info_locked(RumEvent& event, const std::string& web_version = {}) const;
    void merge_rum_context_locked(RumEvent& event, bool embedded_webview = false) const;
    void apply_user_identity_locked(RumEvent& event, bool preserve_existing_user, bool include_anonymous) const;
    bool enqueue(RumEvent event);
    void apply_modifiers(RumEvent& event, bool embedded_webview = false);
    std::string format_event_line(const RumEvent& event) const;
    bool sampled_for(const std::string& measurement) const;
    void track_action(const Action& action, int64_t duration_ns);
    std::optional<Action> current_action_locked() const;
    bool close_current_action_locked(int64_t now_monotonic_ns);
    bool close_current_action_if_needed_locked(int64_t now_monotonic_ns, bool allow_normal_timeout);
    void action_timeout_loop();
    void track_view_locked(View& view, bool is_active);
    std::optional<std::chrono::steady_clock::time_point> run_upload_cycle(bool force_seal);
    void upload_loop();
    void notify_upload_worker();
    void stop_upload_worker();
    void stop_persistence_worker();
    void record_rum_transport_result(bool delete_from_queue, bool retry_later, int status_code, int error_code, int64_t latency_ms);
    void record_log_transport_result(bool delete_from_queue, bool retry_later, int status_code, int error_code, int64_t latency_ms);
    void refill_upload_budget(std::chrono::steady_clock::time_point now);
    std::optional<std::chrono::steady_clock::time_point> upload_request_budget_retry();
    UploadBudgetDecision consume_upload_budget(int64_t payload_bytes);
    static void replay_wake_upload(void* context);
    static int replay_reserve_upload(void* context, int64_t bytes, int64_t* retry_after_ms);
    static int replay_reserve_cache(void* context, const char* path, int64_t bytes, int32_t stream, int discard_new);
    static void replay_move_cache(void* context, const char* source, const char* destination);
    static void replay_release_cache(void* context, const char* path);

    Config config_;
    int64_t sdk_initialized_unix_ns_ = 0;
    int64_t sdk_initialized_monotonic_ns_ = 0;
    std::string session_id_;
    std::string anonymous_user_id_;
    std::string electron_sdk_version_;
    Tags global_context_;
    Tags rum_context_;
    Tags user_tags_;
    std::optional<View> active_view_;
    std::unordered_map<std::string, Action> active_actions_;
    // Both indexes are protected by mutex_. Stop unlinks the list node immediately.
    std::list<Resource> resource_order_;
    std::unordered_map<std::string, std::list<Resource>::iterator> resources_;
    std::size_t active_resource_peak_count_ = 0;
    uint64_t resource_capacity_eviction_count_ = 0;
    std::chrono::steady_clock::time_point next_resource_capacity_log_{};
    // Destroy the Replay module before its host cache quota, including on construction failure.
    std::shared_ptr<CacheQuota> cache_quota_;
    std::unique_ptr<QueueStore> queue_;
    std::unique_ptr<ReplayBridge> replay_;
    std::unique_ptr<QueueStore> log_queue_;
    std::unique_ptr<AsyncPersistence> persistence_;
    std::unique_ptr<NativeMonitoring> native_monitoring_;
    std::unique_ptr<ApplicationLaunchMonitor> application_launch_monitor_;
    std::mutex application_launch_monitor_mutex_;
    ResourceCollectionConfig resource_collection_config_ = default_resource_collection_config();
    ResourceCollectionConfig modifier_privacy_config_ = default_resource_collection_config();
    DataModifierConfig data_modifier_config_;
    TraceConfig trace_config_;
    LogConfig log_config_;
    mutable std::mutex mutex_;
    std::condition_variable action_timeout_cv_;
    std::thread action_timeout_thread_;
    bool stopping_ = false;
    mutable std::mutex log_mutex_;
    mutable std::shared_mutex data_modifier_mutex_;
    mutable std::mutex upload_mutex_;
    std::mutex upload_worker_mutex_;
    std::condition_variable upload_worker_cv_;
    std::thread upload_worker_thread_;
    bool upload_worker_stopping_ = false;
    bool upload_wake_requested_ = false;
    bool session_sampled_ = true;
    bool session_error_sampled_ = false;
    bool cold_launch_emitted_ = false;
    std::atomic<int64_t> rum_events_enqueued_{0};
    std::atomic<int64_t> rum_persistence_failure_count_{0};
    std::atomic<int64_t> rum_upload_success_count_{0};
    std::atomic<int64_t> rum_upload_retry_count_{0};
    std::atomic<int64_t> rum_upload_terminal_failure_count_{0};
    std::atomic<int64_t> logs_enqueued_{0};
    std::atomic<int64_t> logs_dropped_{0};
    std::atomic<int64_t> log_upload_success_count_{0};
    std::atomic<int64_t> log_upload_retry_count_{0};
    std::atomic<int64_t> log_upload_terminal_failure_count_{0};
    std::atomic<int64_t> last_rum_upload_status_code_{0};
    std::atomic<int64_t> last_log_upload_status_code_{0};
    std::atomic<int64_t> last_rum_upload_error_code_{0};
    std::atomic<int64_t> last_log_upload_error_code_{0};
    std::atomic<int64_t> last_rum_upload_latency_ms_{0};
    std::atomic<int64_t> last_log_upload_latency_ms_{0};
    std::chrono::steady_clock::time_point upload_budget_updated_at_ = std::chrono::steady_clock::now();
    double upload_byte_tokens_ = 0;
    double upload_request_tokens_ = 0;
    std::size_t upload_schedule_cursor_ = 0;
    uint64_t rum_package_sequence_ = 0;
    uint64_t log_package_sequence_ = 0;
    std::array<std::chrono::steady_clock::time_point, 3> upload_retry_not_before_{};
    std::array<int, 3> upload_retry_attempts_{};
};

Config from_c_config(const guance_sdk_config* config);
Config from_c_config_v2(const guance_sdk_config_v2* config);

} // namespace guance::rum
