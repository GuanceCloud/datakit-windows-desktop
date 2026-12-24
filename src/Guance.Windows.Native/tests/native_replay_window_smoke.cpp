// Exercise the private engine without adding test exports to the Replay DLL.
#include "../src/replay_module.cpp"

#include <filesystem>
#include <iostream>

namespace guance::rum {
TransportResult send_session_replay_to_dataway(const Config&, const std::string&, const std::string&, uint32_t) {
    std::abort(); // This test never uploads.
}

namespace {
struct ReplayWindowTest {
    static bool check(const ReplayEngine& engine, std::size_t windows, std::size_t overrides) {
        std::cout << "windows=" << engine.windows_.size() << " hidden=" << engine.hidden_.size()
                  << " touch=" << engine.touch_privacy_.size() << " text=" << engine.text_privacy_.size() << '\n';
        return engine.windows_.size() == windows && engine.hidden_.size() == overrides &&
               engine.touch_privacy_.size() == overrides && engine.text_privacy_.size() == overrides;
    }

    static bool exercise(const std::string& cache) {
        ReplayModuleConfig config{};
        config.cache_root = cache.c_str();
        ReplayEngine engine(config, {});
        auto create = [] {
            return CreateWindowW(L"STATIC", L"probe", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr,
                                 GetModuleHandleW(nullptr), nullptr);
        };
        auto keep = create();
        if (!keep) return false;
        const auto live = reinterpret_cast<uintptr_t>(keep);
        engine.register_window(live);
        engine.capture_click(live, "click", 1, 1);
        engine.capture_input(live, "input");
        bool ok = check(engine, 1, 0);
        auto configure = [&](uintptr_t id) {
            engine.register_window(id);
            engine.set_hidden(id, true);
            engine.set_touch_privacy(id, GUANCE_RUM_REPLAY_TOUCH_HIDE);
            engine.set_text_privacy(id, GUANCE_RUM_REPLAY_TEXT_MASK_ALL);
        };
        configure(live);
        for (int i = 0; i < 32; ++i) {
            auto window = create();
            if (!window) return false;
            configure(reinterpret_cast<uintptr_t>(window));
            DestroyWindow(window);
        }
        engine.register_window(live);
        ok &= check(engine, 1, 1);
        ok &= engine.hidden_.count(live) && engine.touch_privacy_.count(live) && engine.text_privacy_.count(live);
        DestroyWindow(keep);
        engine.snapshot_record(0);
        return check(engine, 0, 0) && ok;
    }
};
} // namespace
} // namespace guance::rum

int main() {
    const auto root = std::filesystem::temp_directory_path() / ("guance-replay-window-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const bool passed = guance::rum::ReplayWindowTest::exercise(root.string());
    std::filesystem::remove_all(root);
    return passed ? 0 : 1;
}
