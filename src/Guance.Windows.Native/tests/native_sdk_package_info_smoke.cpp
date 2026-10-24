#include "guance_sdk.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void write(guance_sdk_handle handle, const std::string& input, bool accepted = true) {
    require((guance_sdk_write_electron_bridge_line(handle, input.data(), input.size()) == 1) == accepted,
        "unexpected Electron command result");
}

std::string event_line(const std::string& queue, const std::string& marker) {
    const auto position = queue.find(marker);
    require(position != std::string::npos, "expected event was not persisted");
    const auto previous = queue.rfind('\n', position);
    const auto start = previous == std::string::npos ? 0 : previous + 1;
    return queue.substr(start, queue.find('\n', position) - start);
}
} // namespace

int main() {
    const auto queue = std::filesystem::temp_directory_path() /
        ("guance-sdk-pkg-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto queue_path = queue.string();
    guance_sdk_config config{};
    guance_sdk_config_init(&config);
    config.datakit_url = "http://127.0.0.1:9";
    config.rum_app_id = "sdk-package-info";
    config.cache_path = queue_path.c_str();
    config.http_timeout_ms = 50;
    const auto handle = guance_sdk_init(&config);
    require(handle != nullptr, "SDK initialization failed");
    guance_log_config logging{};
    guance_log_config_init(&logging);
    logging.enable_custom_log = 1;
    require(guance_log_configure(handle, &logging) == 1, "log configuration failed");

    guance_rum_add_action(handle, "plain-native", "custom", 1);
    write(handle, "view,view_id=web-only,sdk_version=3.3.5,sdk_pkg_info=untrusted value=1i 1722300000000000000");
    write(handle, "view,view_id=missing-version,sdk_pkg_info=untrusted value=1i 1722300000000000001");
    write(handle, "@guance-sdk-pkg\telectron=0.1.0-alpha.5");
    write(handle, "@guance-sdk-pkg\telectron=bad\textra=value", false);
    write(handle, "@guance-sdk-pkg\tagent=1.0.0", false);
    guance_rum_add_action(handle, "electron-host", "custom", 1);
    require(guance_log_add(handle, "electron-host-log", "info", nullptr, 0) == 1, "host log rejected");
    write(handle, "view,view_id=electron-web,sdk_version=3.3.6-beta.1,sdk_pkg_info=untrusted value=1i 1722300000000000002");
    write(handle, "view,view_id=electron-no-web value=1i 1722300000000000003");
    // Base64 properties are the existing Browser Log wire format.
    write(handle, "@guance-log\tstatus=info\tmessage=ZWxlY3Ryb24td2ViLWxvZw=="
        "\tproperty-key=c2RrX3ZlcnNpb24=\tproperty-value=My4zLjc="
        "\tproperty-key=c2RrX3BrZ19pbmZv\tproperty-value=dW50cnVzdGVk");
    guance_sdk_shutdown(handle);

    std::string queued;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(queue)) {
        if (!entry.is_regular_file()) continue;
        std::ifstream input(entry.path(), std::ios::binary);
        queued.append(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    }
    const std::string electron = "sdk_pkg_info={\"electron\":\"0.1.0-alpha.5\"}";
    require(event_line(queued, "action_name=plain-native").find("sdk_pkg_info") == std::string::npos,
        "plain Native event unexpectedly has package info");
    require(event_line(queued, "view_id=web-only").find("sdk_pkg_info={\"web\":\"3.3.5\"}") != std::string::npos,
        "Browser-only event lost its web version");
    require(event_line(queued, "view_id=missing-version").find("sdk_pkg_info") == std::string::npos,
        "missing Browser version retained package info");
    for (const auto* marker : {"action_name=electron-host", "message=\"electron-host-log\"", "view_id=electron-no-web"}) {
        require(event_line(queued, marker).find(electron) != std::string::npos,
            "Electron host or versionless Browser event has incorrect package info");
    }
    require(event_line(queued, "view_id=electron-web").find(
        "sdk_pkg_info={\"electron\":\"0.1.0-alpha.5\"\\,\"web\":\"3.3.6-beta.1\"}") != std::string::npos,
        "Electron Browser RUM package info is incorrect");
    require(event_line(queued, "message=\"electron-web-log\"").find(
        "sdk_pkg_info={\"electron\":\"0.1.0-alpha.5\"\\,\"web\":\"3.3.7\"}") != std::string::npos,
        "Electron Browser Log package info is incorrect");
    require(queued.find("untrusted") == std::string::npos, "Browser package info was trusted");
    require(queued.find("sdk_version=3.3.") == std::string::npos, "Browser version overwrote host identity");
    std::filesystem::remove_all(queue);
}
