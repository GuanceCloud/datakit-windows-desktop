#include "guance_sdk.h"

#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
struct Request {
    const char* borrowed;
    std::string id;
    std::string url;
};

struct Event {
    std::string id, url, status;
};

void observe(const char* measurement, guance_data_item* items, uint32_t count, void* context) {
    if (std::strcmp(measurement, "resource") != 0) return;
    Event event;
    for (uint32_t i = 0; i < count; ++i) {
        const auto& item = items[i];
        if (item.value.type != GUANCE_DATA_VALUE_STRING) continue;
        if (std::strcmp(item.key, "resource_id") == 0) event.id = item.value.value.string_value;
        if (std::strcmp(item.key, "resource_url") == 0) event.url = item.value.value.string_value;
        if (std::strcmp(item.key, "resource_status") == 0) event.status = item.value.value.string_value;
    }
    static_cast<std::vector<Event>*>(context)->push_back(std::move(event));
}

bool overlap(guance_sdk_handle sdk, bool automatic, const std::vector<Event>& events) {
    const auto start = automatic ? guance_rum_start_auto_resource : guance_rum_start_resource;
    constexpr size_t count = 128;
    std::vector<Request> requests;
    std::set<uintptr_t> addresses;
    std::set<std::string> ids;
    std::thread producer([&] {
        for (size_t i = 0; i < count; ++i) {
            const auto url = "https://example.test/request/" + std::to_string(i);
            const char* id = start(sdk, url.c_str(), "GET");
            if (!id || !*id) return;
            addresses.insert(reinterpret_cast<uintptr_t>(id));
            ids.insert(id);
            requests.push_back({id, id, url});
        }
    });
    producer.join();
    std::cout << "active=" << requests.size() << " ids=" << ids.size()
              << " distinct_addresses=" << addresses.size() << std::endl;
    // A recycled address proves two different live IDs cannot both be valid.
    // Fail before reading any old pointer in that case.
    if (ids.size() != count || addresses.size() != count) return false;

    // Complete on a different thread after the starting thread has exited.
    // An odd stride visits every slot in this power-of-two batch exactly once.
    for (size_t i = 0; i < count; ++i) {
        const size_t index = (i * 37 + 1) % count;
        const auto& request = requests[index];
        if (request.id != request.borrowed) return false;
        const int status = 200 + static_cast<int>(index % 5);
        guance_rum_stop_resource(sdk, request.borrowed, status, 42);
        if (events.size() != i + 1 || events.back().id != request.id ||
            events.back().url != request.url || events.back().status != std::to_string(status)) return false;
    }
    guance_rum_stop_resource(sdk, requests.front().id.c_str(), 500, 0);
    std::cout << "matched=" << events.size() << std::endl;
    return events.size() == count;
}

bool filtered(guance_sdk_handle sdk, const std::vector<Event>& events) {
    constexpr auto url = "https://example.test/filtered";
    const char* active = guance_rum_start_auto_resource(sdk, url, "GET");
    if (!active || !*active) return false;
    const std::string id(active);
    guance_rum_resource_collection_config filter{};
    guance_rum_resource_collection_config_init(&filter);
    filter.enabled = 0;
    if (!guance_rum_configure_resource_collection(sdk, &filter)) return false;
    const char* rejected = guance_rum_start_auto_resource(sdk, url, "GET");
    const char* invalid = guance_rum_start_resource(nullptr, url, "GET");
    if (!rejected || *rejected || !invalid || *invalid || id != active) return false;
    const char* manual = guance_rum_start_resource(sdk, url, "POST");
    if (!manual || !*manual || id == manual) return false;
    guance_rum_stop_resource_ext(sdk, active, 200, 10, 0, "http", nullptr, nullptr, nullptr);
    guance_rum_stop_resource(sdk, manual, 201, 20);
    return events.size() == 2 && events.front().id == id && events.back().id != id;
}

bool eviction(guance_sdk_handle sdk, const std::vector<Event>& events) {
    const char* first = guance_rum_start_resource(sdk, "https://example.test/first", "GET");
    if (!first || !*first) return false;
    const std::string copy(first);
    std::string last;
    std::thread other([&] {
        for (int i = 0; i < 4096; ++i) {
            last = guance_rum_start_resource(sdk, "https://example.test/next", "POST");
        }
    });
    other.join();
    // A concurrent eviction must not race the caller copying its latest result.
    if (copy != first || last.empty()) return false;
    guance_rum_stop_resource(sdk, copy.c_str(), 500, 0);
    if (!events.empty()) return false;
    guance_rum_stop_resource(sdk, last.c_str(), 201, 42);
    return events.size() == 1 && events.front().id == last;
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string scenario(argv[1]);
    const auto cache = std::filesystem::temp_directory_path() /
        ("guance-resource-id-" + scenario + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto path = cache.string();
    guance_sdk_config config{};
    guance_sdk_config_init(&config);
    config.cache_path = path.c_str();
    config.datakit_url = "http://127.0.0.1:9";
    config.rum_app_id = "resource-id-test";
    config.enable_app_launch_tracking = 0;
    config.http_timeout_ms = 10;
    const auto sdk = guance_sdk_init(&config);
    if (!sdk) return 2;
    std::vector<Event> events;
    guance_data_modifier_config modifiers{};
    guance_data_modifier_config_init(&modifiers);
    modifiers.line_data_modifier = observe;
    modifiers.user_data = &events;
    bool ok = false;
    if (guance_configure_data_modifiers(sdk, &modifiers)) {
        if (scenario == "eviction") ok = eviction(sdk, events);
        else if (scenario == "filtered") ok = filtered(sdk, events);
        else if (scenario == "manual" || scenario == "automatic") ok = overlap(sdk, scenario == "automatic", events);
    }
    guance_sdk_shutdown(sdk);
    std::filesystem::remove_all(cache);
    return ok ? 0 : 1;
}
