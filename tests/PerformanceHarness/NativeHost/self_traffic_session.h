#pragma once
#include "guance_diagnostics.h"
#include <filesystem>
#include <regex>
#include <stdexcept>
#include <vector>

// Loads the optional public C API against the same core DLL as the host.
class SelfTrafficSession {
public:
    SelfTrafficSession() = default;
    SelfTrafficSession(const SelfTrafficSession&) = delete;
    SelfTrafficSession& operator=(const SelfTrafficSession&) = delete;
    ~SelfTrafficSession() {
        if (handle_ && close_) close_(handle_);
        if (module_) FreeLibrary(module_);
    }
    void Start(const std::filesystem::path& sdk, const std::filesystem::path& output) {
        char enabled[4]{};
        if (GetEnvironmentVariableA("GUANCE_PERF_SELF_TRAFFIC", enabled, sizeof(enabled)) != 1 || enabled[0] != '1') return;
        module_ = LoadLibraryExW((sdk.parent_path() / L"guance_windows_diagnostics.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!module_) throw std::runtime_error("Optional diagnostics DLL could not be loaded.");
        close_ = Resolve<decltype(close_)>("guance_diagnostics_close");
        stop_ = Resolve<decltype(stop_)>("guance_diagnostics_stop");
        phase_ = Resolve<decltype(phase_)>("guance_diagnostics_set_phase");
        export_ = Resolve<decltype(export_)>("guance_diagnostics_export");
        auto init = Resolve<decltype(&guance_diagnostics_config_init)>("guance_diagnostics_config_init");
        auto open = Resolve<decltype(&guance_diagnostics_open)>("guance_diagnostics_open");
        auto start = Resolve<decltype(&guance_diagnostics_start)>("guance_diagnostics_start");
        auto status = Resolve<decltype(&guance_diagnostics_status)>("guance_diagnostics_status");
        const auto directory = (output / "self-traffic-store").u8string();
        destination_ = (output / "self-traffic-export").u8string();
        guance_diagnostics_config config{};
        init(&config);
        config.directory = directory.c_str();
        Check(open(&config, &handle_));
        Check(start(handle_));
        std::vector<char> buffer(4096);
        size_t required{};
        Check(status(handle_, buffer.data(), buffer.size(), &required));
        std::smatch match;
        const std::string json(buffer.data());
        if (!std::regex_search(json, match, std::regex("\"session_id\":\"([^\"]+)\"")))
            throw std::runtime_error("Diagnostics session ID missing.");
        session_ = match[1].str();
    }
    void MarkDrain() { if (handle_) Check(phase_(handle_, 1)); }
    void StopAndExport() {
        if (!handle_ || exported_) return;
        Check(stop_(handle_));
        Check(export_(handle_, session_.c_str(), destination_.c_str()));
        exported_ = true;
    }
private:
    static void Check(int result) {
        if (result != GUANCE_DIAGNOSTICS_OK) throw std::runtime_error("Public diagnostics API failed: " + std::to_string(result));
    }
    template<class T> T Resolve(const char* name) {
        auto address = GetProcAddress(module_, name);
        if (!address) throw std::runtime_error("Public diagnostics export missing.");
        return reinterpret_cast<T>(address);
    }
    HMODULE module_{};
    guance_diagnostics_handle handle_{};
    decltype(&guance_diagnostics_close) close_{};
    decltype(&guance_diagnostics_stop) stop_{};
    decltype(&guance_diagnostics_set_phase) phase_{};
    decltype(&guance_diagnostics_export) export_{};
    std::string session_, destination_;
    bool exported_{};
};
