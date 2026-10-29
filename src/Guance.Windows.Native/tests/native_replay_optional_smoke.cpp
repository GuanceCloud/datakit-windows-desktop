#include "guance_sdk.h"

#include <windows.h>

#include <cassert>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>

namespace {
std::filesystem::path executable_path() {
    std::wstring buffer(32768, L'\0');
    const auto count = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    assert(count > 0 && count < buffer.size());
    buffer.resize(count);
    return buffer;
}

struct ReplayFlagCheck {
    bool expected;
    std::atomic<int> observed{0};
    std::atomic<int> invalid{0};
};

void inspect_replay_flag(const char* measurement, guance_data_item* items,
                         uint32_t count, void* user_data) {
    if (std::string(measurement) != "view" && std::string(measurement) != "action") return;
    auto& check = *static_cast<ReplayFlagCheck*>(user_data);
    ++check.observed;
    for (uint32_t i = 0; i < count; ++i) {
        if (std::string(items[i].key) != "session_has_replay") continue;
        if (items[i].value.type != GUANCE_DATA_VALUE_BOOL ||
            (items[i].value.value.bool_value != 0) != check.expected) ++check.invalid;
        return;
    }
    ++check.invalid;
}

bool exercise(bool expected, const std::filesystem::path& cache_root, bool enabled = true) {
    const auto cache_text = cache_root.string();
    guance_sdk_config config{};
    guance_sdk_config_init(&config);
    config.datakit_url = "http://127.0.0.1:1";
    config.rum_app_id = "native-optional-replay-smoke";
    config.cache_path = cache_text.c_str();
    config.session_replay_enabled = enabled ? 1 : 0;
    config.enable_app_launch_tracking = 0;
    const auto sdk = guance_sdk_init(&config);
    if (sdk == nullptr) return false;
    ReplayFlagCheck flags{expected};
    guance_data_modifier_config modifiers{};
    guance_data_modifier_config_init(&modifiers);
    modifiers.line_data_modifier = inspect_replay_flag;
    modifiers.user_data = &flags;
    assert(guance_configure_data_modifiers(sdk, &modifiers) != 0);
    const bool available = guance_rum_is_session_replay_available(sdk) != 0;
    guance_rum_start_session_replay(sdk);
    guance_sdk_diagnostics diagnostics{};
    const bool diagnostics_ok = guance_sdk_get_diagnostics(sdk, &diagnostics) != 0;
    guance_rum_start_view(sdk, "optional-framework-view");
    guance_rum_framework_replay_record record{};
    guance_rum_framework_replay_record_init(&record);
    const std::string json = R"({"type":10,"timestamp":1722300000223,"data":{"wireframes":[]}})";
    record.source = "qt_widgets";
    record.record_json = json.data();
    record.record_json_length = json.size();
    record.timestamp_ms = 1722300000223;
    record.is_full_snapshot = 1;
    const bool framework_ok = (guance_rum_capture_framework_replay_record(sdk, &record) != 0) == expected;
    guance_rum_add_action(sdk, "base-rum-remains-active", "custom", 0);
    const bool rum_ok = guance_sdk_get_diagnostics(sdk, &diagnostics) != 0 && diagnostics.rum_events_enqueued > 0;
    guance_rum_stop_view(sdk);
    guance_sdk_shutdown(sdk);
    const bool flags_ok = flags.observed >= 3 && flags.invalid == 0;
    if (!flags_ok) std::cerr << "Native View/Action session_has_replay missing or incorrect: "
                            << flags.invalid << "/" << flags.observed << "\n";
    return diagnostics_ok && framework_ok && rum_ok && flags_ok && available == expected &&
        (expected || diagnostics.session_replay_sampled == 0);
}
}

int main(int argc, char** argv) {
    const bool child = argc == 2 &&
        (std::string(argv[1]) == "missing" || std::string(argv[1]) == "invalid");
    const auto root = child ? executable_path().parent_path() :
        std::filesystem::temp_directory_path() /
            ("guance-replay-component-smoke-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    const bool own_pass = exercise(!child, root / "cache");
    if (!own_pass) return 1;
    if (child) return 0;
    if (!exercise(false, root / "disabled-cache", false)) return 4;

    const auto source_exe = executable_path();
    const auto copied_exe = root / source_exe.filename();
    const auto source_core = source_exe.parent_path() / L"guance_windows_native.dll";
    const auto copied_core = root / L"guance_windows_native.dll";
    std::filesystem::copy_file(source_exe, copied_exe);
    std::filesystem::copy_file(source_core, copied_core);
    const auto run_child = [&](const wchar_t* mode) {
        std::wstring command = L"\"" + copied_exe.wstring() + L"\" " + mode;
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(copied_exe.c_str(), command.data(), nullptr, nullptr,
                            FALSE, CREATE_NO_WINDOW, nullptr, root.c_str(),
                            &startup, &process)) return false;
        const auto wait = WaitForSingleObject(process.hProcess, 15000);
        DWORD exit_code = 1;
        if (wait == WAIT_OBJECT_0) GetExitCodeProcess(process.hProcess, &exit_code);
        else TerminateProcess(process.hProcess, 1);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return wait == WAIT_OBJECT_0 && exit_code == 0;
    };
    const bool missing_pass = run_child(L"missing");
    std::filesystem::copy_file(copied_core, root / L"guance_windows_replay.dll");
    const bool invalid_pass = run_child(L"invalid");

    const auto canonical_root = std::filesystem::weakly_canonical(root);
    const auto canonical_temp = std::filesystem::weakly_canonical(std::filesystem::temp_directory_path());
    if (canonical_root.parent_path() == canonical_temp) {
        std::error_code cleanup_error;
        std::filesystem::remove_all(canonical_root, cleanup_error);
    }
    if (!missing_pass || !invalid_pass) return 3;
    std::cout << "optional Replay DLL present/missing/invalid smoke passed\n";
    return 0;
}
