#pragma once
#include "cache_owner.h"
#include "json_validator.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>

namespace guance::diagnostics {
namespace fs = std::filesystem;
constexpr uint64_t summary_reserve = 32 * 1024;
constexpr uint64_t max_record_bytes = 4096;
inline bool reparse(const fs::path& path) {
#if defined(_WIN32)
    const auto attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    return fs::is_symlink(fs::symlink_status(path));
#endif
}
inline bool safe_path(const fs::path& path) {
    for (auto part = path; !part.empty(); part = part.parent_path()) {
        if (reparse(part)) return false;
        if (part == part.parent_path()) break;
    }
    return true;
}
inline bool session_name(const std::string& id) {
    if (id.size() < 24 || id.size() > 80 || id.compare(0, 8, "session-") != 0) return false;
    return std::all_of(id.begin() + 8, id.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || c == '-'; });
}
inline std::string json_quote(const std::string& value) {
    std::string output = "\"";
    for (const unsigned char c : value) {
        if (c == '\\' || c == '"') { output += '\\'; output += static_cast<char>(c); }
        else if (c >= 32 && c < 127) output += static_cast<char>(c);
        else output += '?';
    }
    return output + "\"";
}
inline std::string read_bounded(const fs::path& path, uint64_t limit) {
    if (reparse(path) || !fs::is_regular_file(path) || fs::file_size(path) > limit) throw std::runtime_error("invalid diagnostic file");
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("read failed");
    std::string contents(static_cast<size_t>(fs::file_size(path)), '\0');
    if (!contents.empty() && !stream.read(contents.data(), static_cast<std::streamsize>(contents.size()))) throw std::runtime_error("read failed");
    return contents;
}
using guance::json::JsonValidator;
inline bool checkpoint_valid(const std::string& text, const std::string& id) {
    JsonValidator parser(text);
    return parser.valid() && parser.field("schema_version") == "1" && parser.field("session_id") == json_quote(id) &&
        (parser.field("state") == "\"active\"" || parser.field("state") == "\"stopped\"" || parser.field("state") == "\"interrupted\"");
}
inline std::string checkpoint_state(const std::string& text) {
    JsonValidator parser(text);
    if (!parser.valid()) return "\"interrupted\"";
    return parser.field("state");
}
inline std::string interrupt_checkpoint(const std::string& text) {
    JsonValidator parser(text);
    if (!parser.valid()) throw std::runtime_error("invalid checkpoint");
    auto result = parser.replace("state", "\"interrupted\"");
    JsonValidator second(result);
    if (!second.valid()) throw std::runtime_error("invalid checkpoint");
    result = second.replace("incomplete", "true");
    const auto end = result.find_last_of('}');
    result.insert(end, ",\"recovery\":\"last_checkpoint_only\"");
    return result;
}
inline bool within(const fs::path& child, const fs::path& parent) {
    auto a = child.begin();
    for (auto b = parent.begin(); b != parent.end(); ++b, ++a) {
        if (a == child.end()) return false;
#if defined(_WIN32)
        if (_wcsicmp(a->c_str(), b->c_str()) != 0) return false;
#else
        if (*a != *b) return false;
#endif
    }
    return true;
}
inline void atomic_write(const fs::path& path, const std::string& contents) {
    const auto temporary = path.parent_path() / "summary.json.tmp";
    if (reparse(path) || reparse(temporary)) throw std::runtime_error("unsafe diagnostic path");
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        output.flush();
        if (!output) throw std::runtime_error("checkpoint failed");
    }
#if defined(_WIN32)
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) throw std::runtime_error("checkpoint replace failed");
#else
    fs::rename(temporary, path);
#endif
}
struct DirectoryLock {
    explicit DirectoryLock(const fs::path& path) {
        if (reparse(path)) return;
#if defined(_WIN32)
        handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
#else
        handle = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (handle >= 0 && ::flock(handle, LOCK_EX | LOCK_NB) != 0) { ::close(handle); handle = -1; }
#endif
    }
    ~DirectoryLock() {
#if defined(_WIN32)
        if (valid()) CloseHandle(handle);
#else
        if (valid()) ::close(handle);
#endif
    }
    bool valid() const {
#if defined(_WIN32)
        return handle != INVALID_HANDLE_VALUE;
#else
        return handle >= 0;
#endif
    }
#if defined(_WIN32)
    HANDLE handle = INVALID_HANDLE_VALUE;
#else
    int handle = -1;
#endif
};
}
