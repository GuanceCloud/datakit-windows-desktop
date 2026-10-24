#include <guance_log.h>
#include <guance_rum.h>
#include <guance_sdk.h>
#include <guance_trace.h>
#include <stdlib.h>

int main(void) {
    guance_sdk_config sdk_config;
    guance_log_config log_config;
    guance_trace_config trace_config;
    guance_rum_resource_collection_config rum_config;

    guance_sdk_config_init(&sdk_config);
    guance_log_config_init(&log_config);
    guance_trace_config_init(&trace_config);
    guance_rum_resource_collection_config_init(&rum_config);

    int contracts_ok = sdk_config.max_cache_bytes > 0 &&
            sdk_config.max_batch_items > 0 &&
            sdk_config.compress_intake_requests == 1 &&
            sdk_config.flush_interval_ms == 15000 &&
            sdk_config.enable_app_launch_tracking == 1 &&
            log_config.struct_size == sizeof(log_config) &&
            trace_config.struct_size == sizeof(trace_config) &&
            rum_config.struct_size == sizeof(rum_config);
    if (!contracts_ok) return 1;

    sdk_config.datakit_url = "http://127.0.0.1:1";
    sdk_config.rum_app_id = "vcpkg-package-consumer";
    sdk_config.cache_path = getenv("GUANCE_TEST_CACHE_PATH");
    sdk_config.session_replay_enabled = 1;
    sdk_config.enable_app_launch_tracking = 0;
    guance_sdk_handle sdk = guance_sdk_init(&sdk_config);
    if (!sdk) return 2;
    const int available = guance_rum_is_session_replay_available(sdk);
    guance_rum_start_session_replay(sdk);
    guance_sdk_shutdown(sdk);
    const char* expected = getenv("EXPECT_REPLAY");
    return available == (expected && expected[0] == '1') ? 0 : 3;
}
