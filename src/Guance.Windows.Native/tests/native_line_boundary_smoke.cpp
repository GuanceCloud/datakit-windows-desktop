#include "line_protocol.h"
#include "queue_store.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace guance::rum;

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void formatted_records_survive_recovery(const std::filesystem::path& root) {
    auto quota = std::make_shared<CacheQuota>(root, 1024 * 1024, 32);
    const RumEvent good{"action", {{"action_name", "ordinary"}}, {{"duration", int64_t{1}}}, 42};
    const RumEvent multiline{
        "custom\r\nmeasurement",
        {{"action_name", "first\r\nsecond"}, {"tag\nkey", "value\rnext"}},
        {{"field\rkey", int64_t{2}}, {"message", std::string{"stack\r\nline"}}}, 43};
    const auto good_line = format_line_protocol(good);
    std::size_t normalized_line_breaks = 0;
    const auto multiline_line = format_line_protocol(multiline, &normalized_line_breaks);
    require(normalized_line_breaks == 7, "normalization diagnostic count changed");
    for (const auto kind : {QueueStreamKind::rum, QueueStreamKind::log}) {
        const std::string stream = kind == QueueStreamKind::rum ? "rum" : "logs";
        {
            QueueStore queue(root, stream, kind, quota, 50, 65536, 3600);
            require(queue.enqueue(good_line).accepted, "first record was rejected");
            require(queue.enqueue(multiline_line).accepted, "multiline event was rejected instead of normalized");
            require(queue.enqueue(good_line).accepted, "last record was rejected");
            require(queue.seal(), "batch could not be sealed");
        }
        QueueStore recovered(root, stream, kind, quota, 50, 65536, 3600);
        auto batch = recovered.acquire();
        require(bool(batch), "one multiline event destroyed the whole batch during recovery");
        require(batch.lines.size() == 3, "batch record count changed");
        require(batch.lines[0] == good_line && batch.lines[2] == good_line, "neighboring records changed");
        require(std::count(batch.lines[1].begin(), batch.lines[1].end(), '\n') == 1, "record contains extra physical lines");
        RumEvent parsed;
        require(parse_line_protocol(batch.lines[1], parsed), "normalized event is not valid line protocol");
        require(parsed.measurement == "custom  measurement", "measurement CR/LF policy changed");
        require(parsed.tags.at("action_name") == "first  second", "tag value CR/LF policy changed");
        require(parsed.tags.at("tag key") == "value next", "tag key CR/LF policy changed");
        require(std::get<int64_t>(parsed.fields.at("field key")) == 2, "field key CR/LF policy changed");
        require(std::get<std::string>(parsed.fields.at("message")) == "stack\r\nline", "string field lost its existing lossless escaping");
        recovered.complete(batch.lease_id);
        require(!recovered.acquire(), "unexpected duplicate batch");
    }
}

void malformed_records_are_isolated(const std::filesystem::path& root) {
    auto quota = std::make_shared<CacheQuota>(root, 1024 * 1024, 32);
    for (const auto kind : {QueueStreamKind::rum, QueueStreamKind::log}) {
        QueueStore queue(root, kind == QueueStreamKind::rum ? "rum" : "logs", kind, quota, 50, 65536, 3600);
        require(queue.enqueue("first\n").accepted, "first valid record was rejected");
        require(!queue.enqueue("broken\ninjected\n").accepted, "embedded LF was accepted");
        require(!queue.enqueue("broken\rinjected\n").accepted, "embedded CR was accepted");
        require(!queue.enqueue("unterminated").accepted, "unterminated record was accepted");
        require(!queue.enqueue("\n").accepted, "empty record was accepted");
        require(queue.enqueue("last\n").accepted, "last valid record was rejected");
        require(queue.seal(), "valid neighbors could not be sealed");
        auto batch = queue.acquire();
        require(bool(batch) && batch.lines == std::vector<std::string>{"first\n", "last\n"}, "bad input damaged valid neighbors");
        queue.complete(batch.lease_id);
    }
    QueueStore replay(root, "replay", QueueStreamKind::replay, quota, 1, 65536, 3600, false, true);
    const std::string payload = "multipart-content-type\nraw\r\nreplay-body";
    require(replay.enqueue(payload).accepted, "replay framing must remain independent");
    auto batch = replay.acquire();
    require(bool(batch) && batch.lines == std::vector<std::string>{payload}, "replay payload changed");
    replay.complete(batch.lease_id);
}
} // namespace

int main(int argc, char** argv) {
    const auto root = std::filesystem::temp_directory_path() /
        ("guance-line-boundary-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    int result = 0;
    try {
        if (argc > 1 && std::string(argv[1]) == "raw") malformed_records_are_isolated(root);
        else formatted_records_survive_recovery(root);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        result = 1;
    }
    std::filesystem::remove_all(root);
    return result;
}
