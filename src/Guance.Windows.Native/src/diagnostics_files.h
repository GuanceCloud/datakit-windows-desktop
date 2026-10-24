#pragma once
#include "cache_owner.h"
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
/* Validate syntax before returning potentially damaged checkpoints/details. */
class JsonValidator {
public:
    explicit JsonValidator(const std::string& text) : text_(text) {}
    bool valid() { return value(0) && (space(), cursor_ == text_.size()); }
    std::string field(const std::string& name) const {
        const auto found = fields_.find(name);
        return found == fields_.end() ? "" : text_.substr(found->second.first, found->second.second);
    }
    std::string replace(const std::string& name, const std::string& value) const {
        const auto found = fields_.find(name);
        if (found == fields_.end()) throw std::runtime_error("missing checkpoint field");
        auto result = text_;
        result.replace(found->second.first, found->second.second, value);
        return result;
    }
private:
    const std::string& text_;
    size_t cursor_ = 0;
    std::map<std::string, std::pair<size_t, size_t>> fields_;
    void space() { while (cursor_ < text_.size() && (text_[cursor_] == ' ' || text_[cursor_] == '\n' || text_[cursor_] == '\r' || text_[cursor_] == '\t')) ++cursor_; }
    bool take(char c) { space(); if (cursor_ == text_.size() || text_[cursor_] != c) return false; ++cursor_; return true; }
    bool string() {
        if (!take('"')) return false;
        while (cursor_ < text_.size()) {
            const auto c = static_cast<unsigned char>(text_[cursor_++]);
            if (c == '"') return true;
            if (c < 32) return false;
            if (c == '\\') {
                if (cursor_ >= text_.size()) return false;
                const char escape = text_[cursor_++];
                if (escape == 'u') {
                    for (int i = 0; i < 4; ++i) {
                        if (cursor_ == text_.size()) return false;
                        const char h = text_[cursor_++];
                        if (!((h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') || (h >= 'A' && h <= 'F'))) return false;
                    }
                } else if (std::string("\"\\/bfnrt").find(escape) == std::string::npos) return false;
            }
        }
        return false;
    }
    bool value(int depth) {
        if (depth > 24) return false;
        space(); if (cursor_ == text_.size()) return false;
        const char c = text_[cursor_];
        if (c == '"') return string();
        if (c == '{' || c == '[') {
            ++cursor_; const char close = c == '{' ? '}' : ']';
            if (take(close)) return true;
            do {
                space(); const auto key_start = cursor_;
                std::string key;
                if (c == '{') {
                    if (!string()) return false;
                    key = text_.substr(key_start + 1, cursor_ - key_start - 2);
                    if (!take(':')) return false;
                }
                space(); const auto value_start = cursor_;
                if (!value(depth + 1)) return false;
                if (depth == 0 && c == '{' && !fields_.emplace(key, std::make_pair(value_start, cursor_ - value_start)).second) return false;
                if (take(close)) return true;
            } while (take(','));
            return false;
        }
        for (const auto* literal : {"true", "false", "null"}) {
            const auto size = std::strlen(literal);
            if (text_.compare(cursor_, size, literal) == 0) { cursor_ += size; return true; }
        }
        if (c == '-') ++cursor_;
        if (cursor_ == text_.size()) return false;
        if (text_[cursor_] == '0') ++cursor_;
        else {
            if (text_[cursor_] < '1' || text_[cursor_] > '9') return false;
            while (cursor_ < text_.size() && text_[cursor_] >= '0' && text_[cursor_] <= '9') ++cursor_;
        }
        if (cursor_ < text_.size() && text_[cursor_] == '.') {
            ++cursor_; const auto before = cursor_;
            while (cursor_ < text_.size() && text_[cursor_] >= '0' && text_[cursor_] <= '9') ++cursor_;
            if (before == cursor_) return false;
        }
        if (cursor_ < text_.size() && (text_[cursor_] == 'e' || text_[cursor_] == 'E')) {
            ++cursor_;
            if (cursor_ < text_.size() && (text_[cursor_] == '+' || text_[cursor_] == '-')) ++cursor_;
            const auto before = cursor_;
            while (cursor_ < text_.size() && text_[cursor_] >= '0' && text_[cursor_] <= '9') ++cursor_;
            if (before == cursor_) return false;
        }
        return true;
    }
};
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
