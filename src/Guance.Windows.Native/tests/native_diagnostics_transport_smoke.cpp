#include <winsock2.h>
#include <windows.h>
#include <winhttp.h>
#include "guance_diagnostics.h"
#include "diagnostics_json.h"
#include "transport.h"
#include "deflate_test_utils.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <future>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>
using namespace guance::diagnostics;
using namespace guance::rum;
namespace {
struct Request { std::string headers, body; };
class Server {
public:
    Server() {
        WSADATA data{}; assert(WSAStartup(MAKEWORD(2, 2), &data) == 0);
        listener_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); assert(listener_ != INVALID_SOCKET);
        sockaddr_in address{}; address.sin_family = AF_INET; address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        assert(bind(listener_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
        int size = sizeof(address); assert(getsockname(listener_, reinterpret_cast<sockaddr*>(&address), &size) == 0);
        url = "http://127.0.0.1:" + std::to_string(ntohs(address.sin_port));
        assert(listen(listener_, 8) == 0);
        worker_ = std::thread([this] { run(); });
    }
    ~Server() { release(); shutdown(listener_, SD_BOTH); closesocket(listener_); if (worker_.joinable()) worker_.join(); WSACleanup(); }
    void release() { { std::lock_guard lock(mutex_); released_ = true; } cv_.notify_all(); }
    void wait_count(size_t n) {
        std::unique_lock lock(mutex_);
        assert(cv_.wait_for(lock, std::chrono::seconds(8), [&] { return requests_.size() >= n; }));
    }
    std::vector<Request> requests() { std::lock_guard lock(mutex_); return requests_; }
    std::string url;
private:
    SOCKET listener_ = INVALID_SOCKET;
    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool released_ = false;
    std::vector<Request> requests_;
    static void send_text(SOCKET client, const std::string& text) {
        size_t position = 0;
        while (position < text.size()) {
            const auto count = send(client, text.data() + position, static_cast<int>(text.size() - position), 0);
            if (count <= 0) return; position += static_cast<size_t>(count);
        }
    }
    void run() {
        for (size_t index = 0; index < 10; ++index) {
            const auto client = accept(listener_, nullptr, nullptr);
            if (client == INVALID_SOCKET) return;
            DWORD timeout = 5000;
            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
            std::string received; char buffer[4096]; size_t separator = std::string::npos;
            while ((separator = received.find("\r\n\r\n")) == std::string::npos && received.size() < 65536) {
                const auto count = recv(client, buffer, sizeof(buffer), 0); if (count <= 0) break;
                received.append(buffer, count);
            }
            assert(separator != std::string::npos);
            const auto headers = received.substr(0, separator + 4);
            auto normalized = headers;
            std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            const auto length_at = normalized.find("content-length:");
            const auto length = length_at == std::string::npos ? size_t{0} : static_cast<size_t>(std::stoull(normalized.substr(length_at + 15)));
            auto body = received.substr(separator + 4);
            while (body.size() < length) {
                const auto count = recv(client, buffer, sizeof(buffer), 0); if (count <= 0) break;
                body.append(buffer, count);
            }
            assert(body.size() == length);
            {
                std::lock_guard lock(mutex_); requests_.push_back({headers, body});
            }
            cv_.notify_all();
            if (index == 7) {
                std::unique_lock lock(mutex_); cv_.wait(lock, [&] { return released_; });
            }
            if (index == 8) {
                send_text(client, "HTTP/1.1 200 OK\r\nContent-Length: 8\r\n");
                std::this_thread::sleep_for(std::chrono::milliseconds(6000));
            }
            if (index == 6) { // Fail after request submission, before response headers.
                linger reset{1, 0}; setsockopt(client, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&reset), sizeof(reset));
            } else if (index == 4) {
                send_text(client, "HTTP/1.1 307 Temporary Redirect\r\nLocation: " + url + "/redirected\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            } else if (index == 8) {
                send_text(client, "\r\nRESPONSE");
            } else if (index == 9) {
                send_text(client, "HTTP/1.1 200 OK\r\nContent-Length: 100\r\nConnection: close\r\n\r\nabc");
            } else {
                const auto status = index == 1 ? "503 Service Unavailable" : index == 3 ? "400 Bad Request" : "200 OK";
                // SDK never reads the body; presence and encoded length do not
                // justify reporting any response-body bytes.
                send_text(client, std::string("HTTP/1.1 ") + status + "\r\nContent-Type: application/octet-stream\r\nContent-Length: 8\r\nConnection: close\r\n\r\nRESPONSE");
            }
            closesocket(client);
        }
    }
};
std::string json(const std::function<int(char*, size_t, size_t*)>& call) {
    size_t required = 0; assert(call(nullptr, 0, &required) == GUANCE_DIAGNOSTICS_BUFFER_TOO_SMALL);
    std::vector<char> buffer(required + 4096); assert(call(buffer.data(), buffer.size(), &required) == GUANCE_DIAGNOSTICS_OK);
    std::string result(buffer.data()); assert(JsonValidator(result).valid()); return result;
}
uint64_t number(const std::string& text, const std::string& key) {
    const auto position = text.find(json_quote(key) + ":"); assert(position != std::string::npos);
    return std::stoull(text.substr(position + key.size() + 3));
}
}
int main() {
    Server server;
    const auto root = fs::temp_directory_path() / ("guance-diag-transport-" + cache_owner_id());
    const auto root_text = root.u8string();
    guance_diagnostics_config diagnostics{}; guance_diagnostics_config_init(&diagnostics); diagnostics.directory = root_text.c_str();
    guance_diagnostics_handle handle = nullptr; assert(guance_diagnostics_open(&diagnostics, &handle) == 1); assert(guance_diagnostics_start(handle) == 1);
    auto state = json([&](char* b, size_t n, size_t* r) { return guance_diagnostics_status(handle, b, n, r); });
    JsonValidator parser(state); assert(parser.valid()); auto id = parser.field("session_id"); id = id.substr(1, id.size() - 2);
    Config config; config.datakit_url = server.url; config.http_timeout_ms = 2000; config.compress_intake_requests = true;
    const std::vector<std::string> lines{"view,secret_identifier=not-exported message=\"private-body-" + std::string(1000, 'x') + "\" 1000000\n"};
    assert(send_to_dataway(config, {}, 0).status_code == 204); // Empty synthetic success is unobserved.
    assert(send_to_dataway(config, lines, 0).status_code == 200);
    assert(send_logging_to_dataway(config, lines, 0).status_code == 503);
    config.compress_intake_requests = false;
    assert(send_logging_to_dataway(config, lines, 0, 1).status_code == 200);
    assert(send_session_replay_to_dataway(config, "multipart/form-data; boundary=test", "private-replay-payload").status_code == 400);
    assert(send_to_dataway(config, lines, 1).status_code == 200); // Redirect is one invocation.
    const auto failed = send_to_dataway(config, lines, 2);
    assert(failed.status_code == 0 && failed.error_code != 0);
    const auto original_url = config.datakit_url; config.datakit_url = "invalid://bad";
    const auto invalid = send_to_dataway(config, lines, 3); assert(invalid.status_code == 0 && invalid.error_code != 0);
    config.datakit_url = original_url;
    assert(guance_diagnostics_set_phase(handle, GUANCE_DIAGNOSTICS_DRAIN) == 1);
    auto pending = std::async(std::launch::async, [&] { return send_to_dataway(config, lines, 4); });
    server.wait_count(8);
    const auto stop_start = std::chrono::steady_clock::now();
    assert(guance_diagnostics_stop(handle) == 1);
    assert(std::chrono::steady_clock::now() - stop_start < std::chrono::seconds(1));
    const auto summary = json([&](char* b, size_t n, size_t* r) { return guance_diagnostics_summary(handle, id.c_str(), b, n, r); });
    assert(number(summary, "rum.upload_start.observations") == 5);
    assert(number(summary, "rum.upload_end.observations") == 4);
    assert(number(summary, "log.upload_end.observations") == 2);
    assert(number(summary, "log.retry_executed.observations") == 1);
    assert(number(summary, "replay.upload_end.http_failure") == 1);
    assert(number(summary, "in_flight_uploads") == 1);
    assert(number(summary, "rum.upload_end.submitted_body_bytes.samples") == 3); // Invalid URL had no submission.
    const auto details = json([&](char* b, size_t n, size_t* r) { return guance_diagnostics_records(handle, id.c_str(), 0, 100, b, n, r); });
    assert(details.find("private-body") == std::string::npos && details.find("secret_identifier") == std::string::npos);
    assert(details.find("127.0.0.1") == std::string::npos && details.find("private-replay") == std::string::npos);
    assert(details.find("\"request_body_bytes\":null") != std::string::npos);
    assert(details.find("\"response_body_bytes\":null") != std::string::npos);
    const auto requests = server.requests();
    assert(requests[0].headers.find("Content-Encoding: deflate") != std::string::npos);
    assert(guance::test::inflate_zlib_deflate(requests[0].body).find("private-body") != std::string::npos);
    assert(requests[2].headers.find("Content-Encoding:") == std::string::npos);
    assert(requests[3].body == "private-replay-payload");
    const auto expected = requests[0].body.size() + requests[4].body.size() + requests[6].body.size();
    assert(number(summary, "rum.upload_end.submitted_body_bytes") == expected);
    assert(guance_diagnostics_start(handle) == 1);
    server.release(); assert(pending.get().status_code == 200);
    state = json([&](char* b, size_t n, size_t* r) { return guance_diagnostics_status(handle, b, n, r); });
    JsonValidator next_parser(state); assert(next_parser.valid()); auto next_id = next_parser.field("session_id"); next_id = next_id.substr(1, next_id.size() - 2);
    auto new_summary = json([&](char* b, size_t n, size_t* r) { return guance_diagnostics_summary(handle, next_id.c_str(), b, n, r); });
    assert(number(new_summary, "rum.upload_start.observations") == 0);
    config.http_timeout_ms = 100;
    const auto timed_out = send_to_dataway(config, lines, 5);
    if (timed_out.status_code != 0 || timed_out.error_code != ERROR_WINHTTP_TIMEOUT)
        std::cerr << "timeout case status=" << timed_out.status_code << " error=" << timed_out.error_code << '\n';
    assert(timed_out.status_code == 0 && timed_out.error_code == ERROR_WINHTTP_TIMEOUT);
    config.http_timeout_ms = 2000;
    const auto truncated = send_to_dataway(config, lines, 6);
    assert(truncated.status_code == 200); // Existing header-only SDK behavior is unchanged.
    assert(guance_diagnostics_stop(handle) == 1);
    new_summary = json([&](char* b, size_t n, size_t* r) { return guance_diagnostics_summary(handle, next_id.c_str(), b, n, r); });
    assert(number(new_summary, "rum.upload_end.observations") == 2);
    assert(number(new_summary, "rum.upload_end.transport_failure") == 1);
    assert(number(new_summary, "rum.upload_end.success") == 1);
    assert(new_summary.find("\"response_body_bytes\":null") != std::string::npos);
    const auto old_summary = json([&](char* b, size_t n, size_t* r) { return guance_diagnostics_summary(handle, id.c_str(), b, n, r); });
    assert(old_summary == summary);
    guance_diagnostics_close(handle);
    fs::remove_all(root);
    std::cout << "native controlled WinHTTP deflate/plain/replay/retry/redirect/failure/stop tests passed\n";
}
