#include "guance_sdk.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <regex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

std::vector<std::string> views(const std::filesystem::path& path) {
    std::vector<std::string> result;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(path)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".batch") continue;
        std::ifstream stream(entry.path(), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(stream), {}};
        const std::regex pattern("view,[^\\r\\n]*");
        for (auto it = std::sregex_iterator(text.begin(), text.end(), pattern); it != std::sregex_iterator(); ++it)
            result.push_back(it->str());
    }
    std::sort(result.begin(), result.end());
    return result;
}

std::string tag(const std::string& line, const std::string& key) {
    std::smatch match;
    require(std::regex_search(line, match, std::regex("(?:^|,)" + key + "=([^, ]+)")), "missing tag");
    return match[1];
}

int64_t number(const std::string& line, const std::string& key) {
    std::smatch match;
    require(std::regex_search(line, match, std::regex("(?: |,)" + key + "=([0-9]+)i")), "missing cumulative field");
    return std::stoll(match[1]);
}

void same_lifecycle(const std::string& initial, const std::string& next) {
    for (const auto* key : {"view_id", "sdk_data_id", "session_id"})
        require(tag(initial, key) == tag(next, key), "View update identity changed");
    require(initial.substr(initial.rfind(' ')) == next.substr(next.rfind(' ')), "View start timestamp changed");
    require(number(next, "view_update_time") > number(initial, "view_update_time"), "update time did not advance");
    require(number(next, "time_spent") >= number(initial, "time_spent"), "duration decreased");
}
}

int main() {
    try {
        const auto path = std::filesystem::temp_directory_path() /
            ("guance-native-view-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        const auto cache = path.string();
        guance_sdk_config config{};
        guance_sdk_config_init(&config);
        config.datakit_url = "http://127.0.0.1:1";
        config.rum_app_id = "offline-view-test";
        config.cache_path = cache.c_str();
        config.http_timeout_ms = 50;
        config.flush_interval_ms = 100;
        config.enable_app_launch_tracking = 0;
        auto handle = guance_sdk_init(&config);
        require(handle != nullptr, "init failed");
        guance_rum_start_view(handle, "LongStay");
        guance_sdk_flush(handle);
        const auto first = views(path);
        require(first.size() == 1, "StartView + Flush did not persist an initial View");
        const auto initial = first.front();
        require(initial.find("is_active=true") != std::string::npos, "initial View is closed");
        require(tag(initial, "sdk_data_id") == tag(initial, "view_id").substr(0, 16), "dedup id does not match View");
        guance_rum_add_action(handle, "Save", "custom", 1);
        guance_rum_add_error(handle, "synthetic-stack", "synthetic-error", "test", "logger");
        const std::string resource = guance_rum_start_resource(handle, "https://offline.invalid/resource", "GET");
        guance_rum_stop_resource(handle, resource.c_str(), 200, 1);
        for (int i = 0; i < 20; ++i) guance_sdk_flush(handle);
        require(views(path).size() == 1, "frequent Flush emitted extra Views");

        // Leave the page active with no API calls: the existing worker must update it.
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(14);
        auto active = views(path);
        while (active.size() < 2 && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            active = views(path);
        }
        require(active.size() == 2, "active View was not updated by the worker");
        const auto update = active[0] == initial ? active[1] : active[0];
        same_lifecycle(initial, update);
        require(number(update, "view_action_count") == 1 && number(update, "view_error_count") == 1 &&
            number(update, "view_resource_count") == 1, "active counts are not cumulative");
        guance_rum_add_action(handle, "Again", "custom", 1);
        guance_rum_stop_view(handle);
        guance_rum_stop_view(handle);
        for (int i = 0; i < 20; ++i) guance_sdk_flush(handle);
        std::this_thread::sleep_for(std::chrono::seconds(11));
        const auto closed = views(path);
        require(closed.size() == 3, "closed View emitted extra states");
        const auto final = std::find_if(closed.begin(), closed.end(), [](const auto& line) { return line.find("is_active=false") != std::string::npos; });
        require(final != closed.end(), "missing terminal View");
        same_lifecycle(update, *final);
        require(number(*final, "view_action_count") == 2, "terminal count incorrect");
        guance_rum_start_view(handle, "First");
        guance_rum_start_view(handle, "Second");
        guance_rum_stop_view(handle);
        guance_sdk_flush(handle);
        require(views(path).size() == 7, "switch did not emit initial and final states");
        guance_sdk_shutdown(handle);

        const auto unsampled_cache = (path / "unsampled").string();
        config.cache_path = unsampled_cache.c_str();
        config.sample_rate = 0;
        config.session_error_sample_rate = 1;
        handle = guance_sdk_init(&config);
        guance_rum_start_view(handle, "Unsampled");
        guance_rum_stop_view(handle);
        guance_sdk_shutdown(handle);
        require(views(path / "unsampled").empty(), "View bypassed session sampling");
        std::error_code error;
        std::filesystem::remove_all(path, error);
        std::cout << "View initial, periodic, terminal, identity, durable cache and sampling passed\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        return 1;
    }
}
