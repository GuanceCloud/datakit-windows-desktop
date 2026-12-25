#include "rum_core.h"

#include <windows.h>
#include <psapi.h>
#include <malloc.h>
#include <atomic>
#include <filesystem>
#include <iostream>
#include <thread>

namespace {
constexpr size_t capacity = 4096;
constexpr auto url = "https://example.test/resource";
using guance::rum::RumCore;

void sample(RumCore& core, int starts) {
    PROCESS_MEMORY_COUNTERS_EX memory{};
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory));
    _HEAPINFO item{};
    size_t used = 0;
    while (_heapwalk(&item) == _HEAPOK) {
        if (item._useflag == _USEDENTRY) used += item._size;
    }
    const auto snapshot = core.diagnostics();
    std::cout << "starts=" << starts << " active=" << snapshot.active_resource_count
              << " peak=" << snapshot.active_resource_peak_count
              << " evictions=" << snapshot.resource_capacity_eviction_count
              << " crt_heap_used=" << used << " private_bytes=" << memory.PrivateUsage << '\n';
}

bool run(RumCore& core, const std::string& scenario) {
    if (scenario == "growth") {
        for (int i = 1; i <= 100000; ++i) {
            core.start_resource(url, "GET");
            if (i % 20000 == 0) sample(core, i);
        }
        const auto snapshot = core.diagnostics();
        return snapshot.active_resource_count == capacity && snapshot.rum_events_enqueued == 0 &&
               snapshot.active_resource_peak_count == capacity &&
               snapshot.resource_capacity_eviction_count == 100000 - capacity;
    }
    if (scenario == "oldest") {
        const auto first = core.start_auto_resource(url, "GET");
        const auto second = core.start_resource(url, "GET");
        for (size_t i = 2; i < capacity; ++i) core.start_resource(url, "POST");
        const auto latest = core.start_auto_resource(url, "GET");
        core.stop_resource(first.c_str(), 500, 0);
        const auto late = core.diagnostics().rum_events_enqueued;
        core.stop_resource(latest.c_str(), 200, 10);
        core.stop_resource(latest.c_str(), 500, 0);
        core.stop_resource(second.c_str(), 200, 10);
        const auto completed = core.diagnostics().rum_events_enqueued;
        std::cout << "after_late_stop=" << late << " after_valid_stops=" << completed << '\n';
        return late == 0 && completed == 2 && core.diagnostics().active_resource_count == capacity - 2;
    }
    if (scenario == "concurrent") {
        std::atomic<bool> go{false};
        auto start_and_stop = [&] {
            while (!go.load()) std::this_thread::yield();
            for (int i = 0; i < 10000; ++i) {
                const auto id = core.start_resource(url, "GET");
                if (i % 2 == 0) core.stop_resource(id.c_str(), 200, 0);
            }
        };
        std::thread worker(start_and_stop);
        go = true;
        start_and_stop();
        worker.join();
        sample(core, 20000);
        return core.diagnostics().active_resource_count == capacity &&
               core.diagnostics().active_resource_peak_count == capacity;
    }
    if (scenario == "paired") {
        const auto stream = core.start_resource(url, "GET");
        for (int i = 0; i < 100000; ++i) {
            const auto id = core.start_resource(url, "GET");
            core.stop_resource(id.c_str(), 200, 1);
        }
        const auto remaining = core.diagnostics().active_resource_count;
        core.stop_resource(stream.c_str(), 200, 100);
        sample(core, 100001);
        return remaining == 1 && core.diagnostics().active_resource_count == 0 &&
               core.diagnostics().active_resource_peak_count == 2 &&
               core.diagnostics().resource_capacity_eviction_count == 0;
    }
    return false;
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string scenario(argv[1]);
    const auto root = std::filesystem::temp_directory_path() /
        ("guance-resource-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
    guance::rum::Config config;
    config.datakit_url = "http://127.0.0.1:9";
    config.rum_app_id = "resource-capacity";
    config.cache_path = root.string();
    config.http_timeout_ms = 10;
    config.enable_app_launch_tracking = false;
    config.sample_rate = scenario == "oldest" ? 1.0 : 0.0;
    bool passed;
    {
        RumCore core(config);
        passed = run(core, scenario);
        core.shutdown();
        const auto left = core.diagnostics().active_resource_count;
        std::cout << "after_shutdown=" << left << '\n';
        passed = passed && left == 0;
    }
    std::filesystem::remove_all(root);
    return passed ? 0 : 1;
}
