#include "line_protocol.h"

#include <algorithm>
#include <cassert>
#include <iostream>
#include <regex>

int main() {
    assert(guance::rum::sdk_package_info("", "").empty());
    assert(guance::rum::sdk_package_info("", " \t\r\n").empty());
    assert(guance::rum::sdk_package_info("0.1.0-alpha.5", "") ==
        "{\"electron\":\"0.1.0-alpha.5\"}");
    assert(guance::rum::sdk_package_info("", "3.3.5") == "{\"web\":\"3.3.5\"}");
    assert(guance::rum::sdk_package_info("0.1.0-alpha.5", "3.3.5") ==
        "{\"electron\":\"0.1.0-alpha.5\",\"web\":\"3.3.5\"}");
    assert(guance::rum::sdk_package_info("", "a\"b\\c\n") ==
        "{\"web\":\"a\\\"b\\\\c\\u000a\"}");
    const auto monotonic_started = guance::rum::monotonic_time_nanoseconds();
    const auto monotonic_finished = guance::rum::monotonic_time_nanoseconds();
    assert(monotonic_started >= 0);
    assert(monotonic_finished >= monotonic_started);
    assert(guance::rum::is_within_forward_window(1000, 900, 200));
    assert(!guance::rum::is_within_forward_window(900, 1000, 200));
    assert(!guance::rum::is_within_forward_window(1201, 1000, 200));

    guance::rum::RumEvent event;
    event.measurement = "action";
    event.tags["app_id"] = "app id";
    event.tags["action_name"] = "save,button";
    event.tags["custom_keys"] = R"(["label\"quoted","path\\segment"])";
    event.fields["duration"] = int64_t{123};
    event.fields["ratio"] = 0.12345678901234567;
    event.fields["ok"] = true;
    event.fields["message"] = std::string{"a \"quoted\" value"};
    event.fields["multiline"] = std::string{"first\r\nsecond"};
    event.timestamp_ns = 42;
    event.tags["sdk_data_id"] = "caller-value";
    guance::rum::assign_sdk_data_id(event);
    assert(std::regex_match(
        event.tags["sdk_data_id"],
        std::regex("[0-9a-f]{16}")));

    guance::rum::RumEvent view_event;
    view_event.measurement = "view";
    view_event.tags["view_id"] = "0123456789ABCDEFfedcba9876543210";
    guance::rum::assign_sdk_data_id(view_event);
    assert(view_event.tags["sdk_data_id"] == "0123456789ABCDEF");

    guance::rum::RumEvent browser_view_event;
    browser_view_event.measurement = "view";
    browser_view_event.tags["view_id"] = "browser-view-id-001";
    guance::rum::assign_sdk_data_id(browser_view_event);
    assert(browser_view_event.tags["sdk_data_id"] == "browser-view-id-");

    const auto package_id = guance::rum::make_sdk_package_id(0, 1234, 2);
    assert(std::regex_match(
        package_id,
        std::regex("0\\.[0-9A-Za-z]+\\.2\\.[0-9A-Za-z]{12}")));
    assert(guance::rum::add_sdk_package_id(
        "view,sdk_data_id=0123456789abcdef value=1i 1\n",
        package_id) ==
        "view,sdk_data_id=" + package_id + ".0123456789abcdef value=1i 1\n");

    const auto line = guance::rum::format_line_protocol(event);
    assert(line.find("app_id=app\\ id") != std::string::npos);
    assert(line.find("action_name=save\\,button") != std::string::npos);
    assert(line.find("duration=123i") != std::string::npos);
    assert(line.find("ratio=0.12345678901234566") != std::string::npos);
    assert(line.find("message=\"a \\\"quoted\\\" value\"") != std::string::npos);
    assert(line.find("multiline=\"first\\r\\nsecond\"") != std::string::npos);
    assert(std::count(line.begin(), line.end(), '\n') == 1);
    assert(line.rfind(" 42\n") == line.size() - 4);
    guance::rum::RumEvent parsed;
    assert(guance::rum::parse_line_protocol(line, parsed));
    assert(parsed.measurement == event.measurement);
    assert(parsed.tags == event.tags);
    assert(parsed.fields == event.fields);
    assert(parsed.timestamp_ns == event.timestamp_ns);
    std::cout << line;
    return 0;
}
