#include "guance_sdk.h"

#include <windows.h>
#include <crtdbg.h>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>

namespace {
struct Observations {
    std::atomic<int> resources{0};
    std::atomic<int> views{0};
};

void inspect(const char* measurement, guance_data_item* items, uint32_t count, void* context) {
    auto& observations = *static_cast<Observations*>(context);
    std::string signin, id, name, email;
    for (uint32_t i = 0; i < count; ++i) {
        const auto& item = items[i];
        if (std::strcmp(item.key, "is_signin") == 0) signin = item.value.value.string_value;
        if (std::strcmp(item.key, "userid") == 0) id = item.value.value.string_value;
        if (std::strcmp(item.key, "user_name") == 0) name = item.value.value.string_value;
        if (std::strcmp(item.key, "user_email") == 0) email = item.value.value.string_value;
    }
    // One event must contain a complete signed-in identity or the anonymous identity.
    assert(!id.empty());
    assert(signin == "T" || signin == "F");
    if (signin == "T") {
        assert(id == name && id == email);
    } else {
        assert(name.empty() && email.empty());
    }
    if (std::strcmp(measurement, "resource") == 0) ++observations.resources;
    if (std::strcmp(measurement, "view") == 0) ++observations.views;
}
} // namespace

int main() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    const auto cache = std::filesystem::temp_directory_path() /
        ("guance-context-concurrency-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto cache_path = cache.string();
    guance_sdk_config config{};
    guance_sdk_config_init(&config);
    config.cache_path = cache_path.c_str();
    config.datakit_url = "http://127.0.0.1:9";
    config.rum_app_id = "synthetic-context-test";
    config.http_timeout_ms = 10;
    config.enable_app_launch_tracking = 0;
    const auto sdk = guance_sdk_init(&config);
    assert(sdk != nullptr);
    Observations observations;
    guance_data_modifier_config modifiers{};
    guance_data_modifier_config_init(&modifiers);
    modifiers.line_data_modifier = inspect;
    modifiers.user_data = &observations;
    assert(guance_configure_data_modifiers(sdk, &modifiers) == 1);

    std::atomic<bool> go{false}, done{false};
    std::thread writer([&] {
        while (!go.load()) std::this_thread::yield();
        unsigned i = 0;
        while (!done.load()) {
            const auto value = "synthetic-" + std::to_string(i++);
            guance_sdk_set_user(sdk, value.c_str(), value.c_str(), value.c_str());
            guance_sdk_clear_user(sdk);
            if (i % 16 == 0) {
                const auto key = "context_" + std::to_string((i / 16) % 16);
                guance_sdk_add_global_context(sdk, key.c_str(), value.c_str());
                guance_rum_add_rum_context(sdk, key.c_str(), value.c_str());
            }
        }
    });
    constexpr int iterations = 3000;
    std::thread reader([&] {
        go = true;
        for (int i = 0; i < iterations; ++i) {
            const std::string resource = guance_rum_start_resource(sdk, "https://example.test/resource", "GET");
            assert(!resource.empty());
            guance_rum_stop_resource(sdk, resource.c_str(), 200, 1);
            if (i % 100 == 0) {
                guance_rum_start_view(sdk, "First");
                guance_rum_start_view(sdk, "Second");
                // Also exercise callers that already hold the core mutex.
                guance_rum_add_action(sdk, "Action", "click", 1);
                guance_rum_add_error(sdk, "synthetic-stack", "synthetic-error", "custom", "logger");
                guance_rum_stop_view(sdk);
            }
        }
        done = true;
    });
    reader.join();
    writer.join();
    assert(observations.resources == iterations);
    // Each visit now emits both an initial and a terminal View snapshot.
    assert(observations.views == 120);
    guance_sdk_shutdown(sdk);
    std::filesystem::remove_all(cache);
}
