#include "guance_diagnostics.h"
#include <windows.h>
#include <cassert>
#include <filesystem>
#include <string>
int main(int argc, char** argv) {
    assert(argc == 2);
    const auto root = std::filesystem::temp_directory_path() / ("guance-diag-unload-" + std::to_string(GetCurrentProcessId()));
    const auto root_text = root.u8string();
    for (int i = 0; i < 3; ++i) {
        const auto module = LoadLibraryW(std::filesystem::u8path(argv[1]).c_str());
        assert(module);
        const auto init = reinterpret_cast<decltype(&guance_diagnostics_config_init)>(GetProcAddress(module, "guance_diagnostics_config_init"));
        const auto open = reinterpret_cast<decltype(&guance_diagnostics_open)>(GetProcAddress(module, "guance_diagnostics_open"));
        const auto start = reinterpret_cast<decltype(&guance_diagnostics_start)>(GetProcAddress(module, "guance_diagnostics_start"));
        const auto close = reinterpret_cast<decltype(&guance_diagnostics_close)>(GetProcAddress(module, "guance_diagnostics_close"));
        assert(init && open && start && close);
        guance_diagnostics_config config{}; init(&config); config.directory = root_text.c_str();
        guance_diagnostics_handle handle = nullptr;
        assert(open(&config, &handle) == GUANCE_DIAGNOSTICS_OK);
        assert(start(handle) == GUANCE_DIAGNOSTICS_OK);
        close(handle);
        assert(FreeLibrary(module));
        assert(GetModuleHandleW(L"guance_windows_diagnostics.dll") == nullptr);
    }
    std::filesystem::remove_all(root);
}
