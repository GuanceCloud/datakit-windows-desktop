#pragma once
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace guance::json {

class JsonValidator {
public:
    explicit JsonValidator(const std::string& text) : text_(text) {}
    bool valid() { return value(0) && (space(), cursor_ == text_.size()); }
    // Return only string elements of a valid top-level array. Ignore other JSON values.
    std::vector<std::string> string_array() {
        std::vector<std::string> names;
        if (!take('[') || take(']')) return {};
        do {
            space();
            if (cursor_ == text_.size()) return {};
            if (text_[cursor_] == '"') {
                std::string decoded;
                if (!string(&decoded)) return {};
                names.push_back(std::move(decoded));
            } else if (!value(1)) {
                return {};
            }
        } while (take(','));
        if (!take(']')) return {};
        space();
        if (cursor_ != text_.size()) return {};
        return names;
    }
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
    bool hex_quad(unsigned& unit) {
        unit = 0;
        for (int i = 0; i < 4; ++i) {
            if (cursor_ == text_.size()) return false;
            const char ch = text_[cursor_++];
            if (ch >= '0' && ch <= '9') unit = unit * 16 + (ch - '0');
            else if (ch >= 'a' && ch <= 'f') unit = unit * 16 + (ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') unit = unit * 16 + (ch - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool unicode_escape(std::string* decoded) {
        unsigned cp;
        if (!hex_quad(cp)) return false;
        if (!decoded) return true;
        if (cp >= 0xd800 && cp <= 0xdbff) {
            if (text_.compare(cursor_, 2, "\\u") != 0) return false;
            cursor_ += 2;
            unsigned low;
            if (!hex_quad(low) || low < 0xdc00 || low > 0xdfff) return false;
            cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
        } else if (cp >= 0xdc00 && cp <= 0xdfff) {
            return false;
        }
        if (cp < 0x80) {
            decoded->push_back(static_cast<char>(cp));
        } else {
            if (cp >= 0x10000) {
                decoded->push_back(static_cast<char>(0xf0 | (cp >> 18)));
                decoded->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
            } else if (cp >= 0x800) {
                decoded->push_back(static_cast<char>(0xe0 | (cp >> 12)));
            } else {
                decoded->push_back(static_cast<char>(0xc0 | (cp >> 6)));
            }
            if (cp >= 0x800) decoded->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
            decoded->push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        }
        return true;
    }
    bool string(std::string* decoded = nullptr) {
        if (!take('"')) return false;
        while (cursor_ < text_.size()) {
            char ch = text_[cursor_++];
            if (ch == '"') return true;
            if (static_cast<unsigned char>(ch) < 32) return false;
            if (ch == '\\') {
                if (cursor_ == text_.size()) return false;
                ch = text_[cursor_++];
                switch (ch) {
                case 'u': if (!unicode_escape(decoded)) return false; continue;
                case 'b': ch = '\b'; break;
                case 'f': ch = '\f'; break;
                case 'n': ch = '\n'; break;
                case 'r': ch = '\r'; break;
                case 't': ch = '\t'; break;
                case '"': case '\\': case '/': break;
                default: return false;
                }
            }
            if (decoded) decoded->push_back(ch);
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

} // namespace guance::json
