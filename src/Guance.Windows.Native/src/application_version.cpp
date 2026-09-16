#include "application_version.h"

#if defined(_WIN32)
#include <windows.h>

#include <cwchar>
#include <vector>
#endif

namespace guance::rum {
namespace {

#if defined(_WIN32)
struct LanguageAndCodePage {
    WORD language;
    WORD code_page;
};

std::wstring current_executable_path() {
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        const DWORD length = GetModuleFileNameW(
            nullptr,
            buffer.data(),
            static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            return {};
        }
        if (length < buffer.size() - 1) {
            return std::wstring(buffer.data(), length);
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::string utf8_from_wide(const wchar_t* value, UINT length) {
    while (length > 0 && value[length - 1] == L'\0') {
        --length;
    }
    if (length == 0) {
        return {};
    }

    const int utf8_length = WideCharToMultiByte(
        CP_UTF8,
        0,
        value,
        static_cast<int>(length),
        nullptr,
        0,
        nullptr,
        nullptr);
    if (utf8_length <= 0) {
        return {};
    }

    std::string result(static_cast<size_t>(utf8_length), '\0');
    WideCharToMultiByte(
        CP_UTF8,
        0,
        value,
        static_cast<int>(length),
        result.data(),
        utf8_length,
        nullptr,
        nullptr);
    return result;
}

std::string query_version_string(
    const std::vector<BYTE>& version_info,
    WORD language,
    WORD code_page,
    const wchar_t* name) {
    wchar_t query[80]{};
    std::swprintf(
        query,
        sizeof(query) / sizeof(query[0]),
        L"\\StringFileInfo\\%04x%04x\\%ls",
        language,
        code_page,
        name);

    void* value = nullptr;
    UINT length = 0;
    if (!VerQueryValueW(
            version_info.data(),
            query,
            &value,
            &length) ||
        value == nullptr) {
        return {};
    }
    return utf8_from_wide(static_cast<const wchar_t*>(value), length);
}

std::string fixed_product_version(const std::vector<BYTE>& version_info) {
    void* value = nullptr;
    UINT length = 0;
    if (!VerQueryValueW(
            version_info.data(),
            L"\\",
            &value,
            &length) ||
        value == nullptr ||
        length < sizeof(VS_FIXEDFILEINFO)) {
        return {};
    }

    const auto* fixed = static_cast<const VS_FIXEDFILEINFO*>(value);
    if (fixed->dwSignature != 0xFEEF04BD ||
        (fixed->dwProductVersionMS == 0 && fixed->dwProductVersionLS == 0)) {
        return {};
    }

    return std::to_string(HIWORD(fixed->dwProductVersionMS)) + "." +
        std::to_string(LOWORD(fixed->dwProductVersionMS)) + "." +
        std::to_string(HIWORD(fixed->dwProductVersionLS)) + "." +
        std::to_string(LOWORD(fixed->dwProductVersionLS));
}

std::string detect_current_application_version() {
    const auto path = current_executable_path();
    if (path.empty()) {
        return "unknown";
    }

    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &ignored);
    if (size == 0) {
        return "unknown";
    }

    std::vector<BYTE> version_info(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, version_info.data())) {
        return "unknown";
    }

    void* translations_value = nullptr;
    UINT translations_size = 0;
    if (VerQueryValueW(
            version_info.data(),
            L"\\VarFileInfo\\Translation",
            &translations_value,
            &translations_size) &&
        translations_value != nullptr) {
        const auto* translations =
            static_cast<const LanguageAndCodePage*>(translations_value);
        const size_t count = translations_size / sizeof(LanguageAndCodePage);
        for (size_t index = 0; index < count; ++index) {
            auto version = query_version_string(
                version_info,
                translations[index].language,
                translations[index].code_page,
                L"ProductVersion");
            if (!version.empty()) {
                return version;
            }
        }
        for (size_t index = 0; index < count; ++index) {
            auto version = query_version_string(
                version_info,
                translations[index].language,
                translations[index].code_page,
                L"FileVersion");
            if (!version.empty()) {
                return version;
            }
        }
    }

    auto version = fixed_product_version(version_info);
    return version.empty() ? "unknown" : version;
}
#else
std::string detect_current_application_version() {
    return "unknown";
}
#endif

} // namespace

const std::string& current_application_version() {
    static const std::string version = detect_current_application_version();
    return version;
}

} // namespace guance::rum
