#pragma once

#include <cstdint>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <variant>

namespace guance::rum {

using FieldValue = std::variant<std::nullptr_t, bool, int64_t, double, std::string>;
using Tags = std::map<std::string, std::string>;
using Fields = std::map<std::string, FieldValue>;

struct RumEvent {
    std::string measurement;
    Tags tags;
    Fields fields;
    int64_t timestamp_ns = 0;
    // Native context keys must survive as tags; Browser-declared names may survive on either side.
    std::set<std::string> custom_tag_candidates;
    std::set<std::string> browser_custom_candidates;
    bool browser_custom_keys_field = false;
};

// CR/LF in measurements, tag keys/values and field keys become escaped spaces.
// String fields keep their lossless escaping. The optional count excludes string fields.
std::string format_line_protocol(const RumEvent& event, std::size_t* normalized_line_breaks = nullptr);
bool parse_line_protocol(std::string_view line, RumEvent& event);
std::string json_quote_string(const std::string& value);
void assign_sdk_data_id(RumEvent& event);
std::string sdk_package_info(const std::string& electron_version, const std::string& web_version);
std::string add_sdk_package_id(std::string line, const std::string& package_id);
std::string make_sdk_package_id(
    uint64_t sequence,
    uint32_t process_id,
    std::size_t data_count);
int64_t unix_time_nanoseconds();
int64_t monotonic_time_nanoseconds();
bool is_within_forward_window(int64_t timestamp, int64_t previous_timestamp, int64_t window);
std::string uuid32();

} // namespace guance::rum
