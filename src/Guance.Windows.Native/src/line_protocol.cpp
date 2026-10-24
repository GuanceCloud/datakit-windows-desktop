#include "line_protocol.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <limits>
#include <locale>
#include <random>
#include <sstream>
#include <vector>
#include <stdexcept>

#if defined(GUANCE_WINDOWS_NATIVE_WINDOWS)
#include <windows.h>
#include <bcrypt.h>
#endif

namespace guance::rum {

namespace {

constexpr std::string_view kBase36Characters = "0123456789abcdefghijklmnopqrstuvwxyz";
constexpr std::string_view kBase62Characters = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

void fill_secure_random(unsigned char* destination, std::size_t length) {
#if defined(GUANCE_WINDOWS_NATIVE_WINDOWS)
    if (BCryptGenRandom(
            nullptr,
            destination,
            static_cast<ULONG>(length),
            BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0) {
        return;
    }
#endif
    std::random_device random;
    for (std::size_t index = 0; index < length; ++index) {
        destination[index] = static_cast<unsigned char>(random());
    }
}

std::string encode_base(uint64_t value, std::string_view characters) {
    if (value == 0) {
        return "0";
    }

    std::string encoded;
    while (value > 0) {
        encoded.push_back(characters[value % characters.size()]);
        value /= characters.size();
    }
    std::reverse(encoded.begin(), encoded.end());
    return encoded;
}

std::string random_base62(std::size_t length) {
    std::string result;
    result.reserve(length);
    while (result.size() < length) {
        unsigned char random_byte = 0;
        fill_secure_random(&random_byte, 1);
        if (random_byte >= 248) {
            continue;
        }
        result.push_back(kBase62Characters[random_byte % kBase62Characters.size()]);
    }
    return result;
}

char normalize_identifier_character(char value, std::size_t& normalized_line_breaks) {
    if (value == '\r' || value == '\n') {
        ++normalized_line_breaks;
        return ' ';
    }
    return value;
}

std::string escape_measurement(std::string value, std::size_t& normalized_line_breaks) {
    std::string out;
    out.reserve(value.size());
    for (const char raw : value) {
        const char c = normalize_identifier_character(raw, normalized_line_breaks);
        if (c == ',' || c == ' ') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

std::string escape_key(std::string value, std::size_t& normalized_line_breaks) {
    std::string out;
    out.reserve(value.size());
    for (const char raw : value) {
        const char c = normalize_identifier_character(raw, normalized_line_breaks);
        if (c == ',' || c == ' ' || c == '=') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

std::string escape_field_string(std::string value) {
    std::string out;
    out.reserve(value.size());
    for (const char c : value) {
        if (c == '\r') {
            out.append("\\r");
            continue;
        }
        if (c == '\n') {
            out.append("\\n");
            continue;
        }
        if (c == '\\' || c == '"') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

std::string field_value_to_string(const FieldValue& value) {
    return std::visit([](const auto& v) -> std::string {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, std::nullptr_t>) {
            return "\"\"";
        } else if constexpr (std::is_same_v<T, bool>) {
            return v ? "true" : "false";
        } else if constexpr (std::is_same_v<T, int64_t>) {
            return std::to_string(v) + "i";
        } else if constexpr (std::is_same_v<T, double>) {
            std::ostringstream ss;
            ss.imbue(std::locale::classic());
            ss << std::setprecision(std::numeric_limits<double>::max_digits10) << v;
            auto result = ss.str();
            if (result.find_first_of(".eE") == std::string::npos) {
                result += ".0";
            }
            return result;
        } else {
            return "\"" + escape_field_string(v) + "\"";
        }
    }, value);
}

std::string unescape(std::string_view value) {
    std::string result;
    result.reserve(value.size());
    bool escaped = false;
    for (const char character : value) {
        if (escaped) {
            result.push_back(character);
            escaped = false;
        } else if (character == '\\') {
            escaped = true;
        } else {
            result.push_back(character);
        }
    }
    if (escaped) {
        result.push_back('\\');
    }
    return result;
}

std::string unescape_field_string(std::string_view value) {
    std::string result;
    result.reserve(value.size());
    for (std::size_t index = 0; index < value.size(); ++index) {
        if (value[index] != '\\' || index + 1 >= value.size()) {
            result.push_back(value[index]);
            continue;
        }
        const char escaped = value[++index];
        if (escaped == 'r') {
            result.push_back('\r');
        } else if (escaped == 'n') {
            result.push_back('\n');
        } else {
            result.push_back(escaped);
        }
    }
    return result;
}

std::vector<std::string_view> split_unescaped(
    std::string_view value,
    char separator,
    bool honor_quotes) {
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    bool escaped = false;
    bool quoted = false;
    for (std::size_t index = 0; index < value.size(); ++index) {
        const char character = value[index];
        if (escaped) {
            escaped = false;
            continue;
        }
        if (character == '\\') {
            escaped = true;
            continue;
        }
        if (honor_quotes && character == '"') {
            quoted = !quoted;
            continue;
        }
        if (!quoted && character == separator) {
            parts.push_back(value.substr(start, index - start));
            start = index + 1;
        }
    }
    if (quoted) {
        return {};
    }
    parts.push_back(value.substr(start));
    return parts;
}

std::size_t find_unescaped(std::string_view value, char character) {
    bool escaped = false;
    for (std::size_t index = 0; index < value.size(); ++index) {
        if (escaped) {
            escaped = false;
        } else if (value[index] == '\\') {
            escaped = true;
        } else if (value[index] == character) {
            return index;
        }
    }
    return std::string_view::npos;
}

bool parse_int64(std::string_view value, int64_t& result) {
    try {
        std::size_t consumed = 0;
        const auto parsed = std::stoll(std::string(value), &consumed);
        if (consumed != value.size()) {
            return false;
        }
        result = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_field_value(std::string_view value, FieldValue& result) {
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
        result = unescape_field_string(value.substr(1, value.size() - 2));
        return true;
    }
    if (value == "true" || value == "false") {
        result = value == "true";
        return true;
    }
    if (!value.empty() && value.back() == 'i') {
        int64_t parsed = 0;
        if (!parse_int64(value.substr(0, value.size() - 1), parsed)) {
            return false;
        }
        result = parsed;
        return true;
    }
    std::istringstream input{std::string(value)};
    input.imbue(std::locale::classic());
    double parsed = 0;
    input >> std::noskipws >> parsed;
    if (!input || input.peek() != std::char_traits<char>::eof()) {
        return false;
    }
    result = parsed;
    return true;
}

} // namespace

std::string format_line_protocol(const RumEvent& event, std::size_t* normalized_line_breaks) {
    if (event.fields.empty()) {
        throw std::invalid_argument("line protocol requires at least one field");
    }

    std::ostringstream ss;
    std::size_t normalized = 0;
    ss << escape_measurement(event.measurement, normalized);
    for (const auto& [key, value] : event.tags) {
        if (value.empty()) {
            continue;
        }
        ss << "," << escape_key(key, normalized) << "=" << escape_key(value, normalized);
    }

    ss << " ";
    bool first = true;
    for (const auto& [key, value] : event.fields) {
        if (!first) {
            ss << ",";
        }
        first = false;
        ss << escape_key(key, normalized) << "=" << field_value_to_string(value);
    }

    ss << " " << event.timestamp_ns << "\n";
    if (normalized_line_breaks != nullptr) *normalized_line_breaks = normalized;
    return ss.str();
}

bool parse_line_protocol(std::string_view line, RumEvent& event) {
    if (line.empty() || line.back() != '\n') {
        return false;
    }
    line.remove_suffix(1);
    if (line.empty() ||
        line.find_first_of("\r\n") != std::string_view::npos ||
        line.find('\0') != std::string_view::npos) {
        return false;
    }

    const auto first_space = find_unescaped(line, ' ');
    if (first_space == std::string_view::npos) {
        return false;
    }
    bool escaped = false;
    bool quoted = false;
    std::size_t second_space = std::string_view::npos;
    for (std::size_t index = first_space + 1; index < line.size(); ++index) {
        const char character = line[index];
        if (escaped) {
            escaped = false;
        } else if (character == '\\') {
            escaped = true;
        } else if (character == '"') {
            quoted = !quoted;
        } else if (!quoted && character == ' ') {
            second_space = index;
            break;
        }
    }
    if (second_space == std::string_view::npos || quoted) {
        return false;
    }

    RumEvent parsed;
    const auto head_parts = split_unescaped(line.substr(0, first_space), ',', false);
    if (head_parts.empty() || head_parts.front().empty()) {
        return false;
    }
    parsed.measurement = unescape(head_parts.front());
    for (std::size_t index = 1; index < head_parts.size(); ++index) {
        const auto equals = find_unescaped(head_parts[index], '=');
        if (equals == std::string_view::npos || equals == 0) {
            return false;
        }
        parsed.tags[unescape(head_parts[index].substr(0, equals))] =
            unescape(head_parts[index].substr(equals + 1));
    }

    const auto field_parts = split_unescaped(
        line.substr(first_space + 1, second_space - first_space - 1),
        ',',
        true);
    if (field_parts.empty()) {
        return false;
    }
    for (const auto part : field_parts) {
        const auto equals = find_unescaped(part, '=');
        if (equals == std::string_view::npos || equals == 0) {
            return false;
        }
        FieldValue value;
        if (!parse_field_value(part.substr(equals + 1), value)) {
            return false;
        }
        parsed.fields[unescape(part.substr(0, equals))] = std::move(value);
    }
    if (!parse_int64(line.substr(second_space + 1), parsed.timestamp_ns)) {
        return false;
    }
    event = std::move(parsed);
    return true;
}

std::string sdk_package_info(const std::string& electron_version, const std::string& web_version) {
    const auto quote = [](const std::string& value) {
        std::string result = "\"";
        constexpr char hex[] = "0123456789abcdef";
        for (unsigned char character : value) {
            if (character == '"' || character == '\\') {
                result += '\\';
                result += static_cast<char>(character);
            } else if (character < 0x20) {
                result += "\\u00";
                result += hex[character >> 4];
                result += hex[character & 0x0f];
            } else {
                result += static_cast<char>(character);
            }
        }
        return result + '"';
    };
    std::string result;
    if (!electron_version.empty()) result = "\"electron\":" + quote(electron_version);
    if (web_version.find_first_not_of(" \t\r\n") != std::string::npos) {
        if (!result.empty()) result += ',';
        result += "\"web\":" + quote(web_version);
    }
    return result.empty() ? std::string{} : "{" + result + "}";
}

void assign_sdk_data_id(RumEvent& event) {
    if (event.measurement == "view") {
        const auto view_id = event.tags.find("view_id");
        if (view_id != event.tags.end() && view_id->second.size() >= 16) {
            event.tags["sdk_data_id"] = view_id->second.substr(0, 16);
            return;
        }
    }
    event.tags["sdk_data_id"] = uuid32().substr(0, 16);
}

std::string add_sdk_package_id(std::string line, const std::string& package_id) {
    static constexpr std::string_view marker = ",sdk_data_id=";
    if (package_id.empty()) {
        return line;
    }

    const auto is_escaped = [&line](std::size_t index) {
        std::size_t backslash_count = 0;
        while (index > 0 && line[--index] == '\\') {
            ++backslash_count;
        }
        return backslash_count % 2 != 0;
    };
    auto tags_end = std::string::npos;
    for (std::size_t index = 0; index < line.size(); ++index) {
        if (line[index] == ' ' && !is_escaped(index)) {
            tags_end = index;
            break;
        }
    }

    std::size_t search_index = 0;
    while (true) {
        const auto marker_index = line.find(marker, search_index);
        if (marker_index == std::string::npos ||
            (tags_end != std::string::npos && marker_index >= tags_end)) {
            return line;
        }
        if (!is_escaped(marker_index)) {
            line.insert(marker_index + marker.size(), package_id + ".");
            return line;
        }
        search_index = marker_index + marker.size();
    }
}

std::string make_sdk_package_id(
    uint64_t sequence,
    uint32_t process_id,
    std::size_t data_count) {
    return encode_base(sequence, kBase36Characters) + "." +
        encode_base(process_id, kBase62Characters) + "." +
        std::to_string(data_count) + "." +
        random_base62(12);
}

int64_t unix_time_nanoseconds() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
}

int64_t monotonic_time_nanoseconds() {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
}

bool is_within_forward_window(int64_t timestamp, int64_t previous_timestamp, int64_t window) {
    if (timestamp < previous_timestamp || window < 0) {
        return false;
    }
    const auto elapsed = static_cast<uint64_t>(timestamp) - static_cast<uint64_t>(previous_timestamp);
    return elapsed <= static_cast<uint64_t>(window);
}

std::string uuid32() {
    static constexpr char hex[] = "0123456789abcdef";
    std::array<unsigned char, 16> bytes{};
    fill_secure_random(bytes.data(), bytes.size());
    bytes[6] = static_cast<unsigned char>((bytes[6] & 0x0f) | 0x40);
    bytes[8] = static_cast<unsigned char>((bytes[8] & 0x3f) | 0x80);

    std::string out;
    out.reserve(32);
    for (const auto byte : bytes) {
        out.push_back(hex[(byte >> 4) & 0x0f]);
        out.push_back(hex[byte & 0x0f]);
    }
    return out;
}

} // namespace guance::rum
