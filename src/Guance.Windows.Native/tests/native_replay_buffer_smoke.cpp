#include "replay_module.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>

using namespace guance::rum;

extern "C" const ReplayModuleApi* guance_replay_get_api();

namespace {
struct Writes {
    int count = 0;
    int64_t bytes = 0;
};

int reserve(void* context, const char*, int64_t bytes, int32_t, int) {
    auto& writes = *static_cast<Writes*>(context);
    ++writes.count;
    writes.bytes += bytes;
    return 0; // Observe attempted persistence without writing or uploading a batch.
}
} // namespace

int main() {
    const auto* api = guance_replay_get_api();
    const auto root = std::filesystem::temp_directory_path() /
        ("guance-replay-buffer-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto cache = root.string();
    ReplayModuleConfig config{};
    config.size = sizeof(config);
    config.abi_version = kReplayModuleAbi;
    config.cache_root = cache.c_str();
    config.on_error_sample_rate = 1;
    config.segment_record_limit = 1;
    config.segment_bytes_limit = 1024 * 1024;
    Writes writes;
    ReplayModuleHost host{};
    host.size = sizeof(host);
    host.abi_version = kReplayModuleAbi;
    host.context = &writes;
    host.reserve_cache = reserve;
    host.move_cache = [](void*, const char*, const char*) {};
    host.release_cache = [](void*, const char*) {};

    bool passed = true;
    auto exercise = [&](int records, int payload_size, bool stop) {
        writes = {};
        void* engine = api->create(&config, &host);
        if (!engine) return false;
        const std::string json = R"({"value":")" + std::string(payload_size, 'x') + R"("})";
        bool captured = true;
        for (int i = 0; i < records; ++i) {
            captured &= api->capture_browser_record(engine, nullptr, "view", json.data(), json.size(), 123 + i, 0) != 0;
        }
        if (stop) api->stop(engine);
        const bool buffered = writes.count == 0;
        api->notify_error(engine);
        ReplayModuleState state{};
        state.size = sizeof(state);
        api->state(engine, &state);
        std::cout << "records=" << records << " stopped=" << stop << " recording=" << state.recording
                  << " writes=" << writes.count << " bytes=" << writes.bytes << "\n";
        bool ok = captured && buffered;
        if (stop) {
            ok &= !state.recording && writes.count == 0;
            writes = {};
            api->start(engine);
            ok &= api->capture_browser_record(engine, nullptr, "view", json.data(), json.size(), 456, 0) != 0;
            ok &= writes.count == 1;
        } else {
            ok &= state.recording && writes.count > 0 && writes.count <= 128 && writes.bytes <= 8 * 1024 * 1024;
            if (records == 3) ok &= writes.count == 3;
        }
        api->destroy(engine);
        return ok;
    };
    passed &= exercise(1, 8, true);
    passed &= exercise(3, 8, false);
    passed &= exercise(160, 8, false);
    passed &= exercise(20, 512 * 1024, false);
    std::filesystem::remove_all(root);
    return passed ? 0 : 1;
}
