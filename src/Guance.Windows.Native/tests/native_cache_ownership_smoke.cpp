#include "queue_store.h"
#include "cache_namespace.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#endif

using namespace guance::rum;
namespace fs = std::filesystem;

void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }

bool wait_file(const fs::path& path) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < until) {
        if (fs::exists(path)) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

void process_test(const fs::path& executable, const fs::path& root, bool crash) {
#if defined(_WIN32)
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    auto command = L"\"" + executable.wstring() + L"\" child \"" + root.wstring() + L"\"";
    require(CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
        nullptr, nullptr, &startup, &child) != FALSE, "CreateProcess");
    CloseHandle(child.hThread);
    struct Cleanup {
        HANDLE process;
        ~Cleanup() { if (WaitForSingleObject(process, 0) == WAIT_TIMEOUT) TerminateProcess(process, 99); CloseHandle(process); }
    } cleanup{child.hProcess};
#else
    const auto pid = fork();
    require(pid >= 0, "fork");
    if (pid == 0) { execl(executable.c_str(), executable.c_str(), "child", root.c_str(), nullptr); std::_Exit(98); }
    struct Cleanup { pid_t pid; ~Cleanup() { if (waitpid(pid, nullptr, WNOHANG) == 0) { kill(pid, SIGKILL); waitpid(pid, nullptr, 0); } } } cleanup{pid};
#endif
    require(wait_file(root / "acquired"), "child handshake timed out");
    std::ifstream input(root / "acquired");
    std::string original;
    std::getline(input, original);
    input.close();
    auto quota = std::make_shared<CacheQuota>(root, 1024 * 1024, 64);
    QueueStore peer(root, "rum", QueueStreamKind::rum, quota, 1, 4096, 3600);
    require(!peer.acquire(), "peer stole live process lease");
    peer.complete(original);
    peer.abandon(original);
    require(fs::exists(original), "peer released foreign process lease");
    if (crash) {
#if defined(_WIN32)
        require(TerminateProcess(child.hProcess, 23) != FALSE, "kill child");
#else
        kill(pid, SIGKILL);
#endif
    } else { std::ofstream(root / "release").close(); }
#if defined(_WIN32)
    require(WaitForSingleObject(child.hProcess, 10000) == WAIT_OBJECT_0, "child exit timeout");
#else
    waitpid(pid, nullptr, 0);
#endif
    const auto recovered = peer.acquire();
    require(bool(recovered) && recovered.lines.front() == "child-owned\n", "running peer did not recover owner death");
    require(recovered.lease_id != original, "crash recovery reused lease ID");
    peer.complete(recovered.lease_id);
    require(!peer.acquire(), "recovery delivered duplicate");
}

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "child") {
            const fs::path root(argv[2]);
            auto quota = std::make_shared<CacheQuota>(root, 1024 * 1024, 64);
            QueueStore child(root, "rum", QueueStreamKind::rum, quota, 1, 4096, 3600);
            require(child.enqueue("child-owned\n").accepted, "child enqueue");
            const auto lease = child.acquire();
            require(bool(lease), "child acquire");
            { std::ofstream output(root / "acquired.tmp"); output << lease.lease_id << '\n'; }
            fs::rename(root / "acquired.tmp", root / "acquired");
            require(wait_file(root / "release"), "child release timeout");
            return 0;
        }
        const auto root = fs::temp_directory_path() / ("guance-ownership-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        auto quota = std::make_shared<CacheQuota>(root, 1024 * 1024, 64);
        if (argc > 1 && std::string(argv[1]) == "process") {
            process_test(fs::absolute(argv[0]), root / "normal", false);
            process_test(fs::absolute(argv[0]), root / "crash", true);
        } else if (argc > 1 && std::string(argv[1]) == "live") {
            QueueStore a(root, "rum", QueueStreamKind::rum, quota, 1, 4096, 3600);
            require(a.enqueue("held\n").accepted, "enqueue");
            const auto first = a.acquire();
            require(bool(first), "first acquire");
            QueueStore b(root, "rum", QueueStreamKind::rum, quota, 1, 4096, 3600);
            require(!b.acquire(), "live lease stolen");
            a.abandon(first.lease_id);
            const auto retry = a.acquire();
            require(bool(retry) && retry.lease_id != first.lease_id, "lease ID reused");
            a.complete(first.lease_id);
            b.complete(retry.lease_id);
            b.abandon(retry.lease_id);
            require(fs::exists(retry.lease_id), "foreign or stale completion removed live lease");
            a.abandon(retry.lease_id);
            require(bool(b.acquire()), "peer cannot discover new ready batch");
        } else {
            require(cache_digest("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA256 vector");
            const auto a_scope = cache_scope("a", "", "http://127.0.0.1:1", "ignored");
            require(a_scope != cache_scope("b", "", "http://127.0.0.1:1", "ignored"), "app scope");
            require(a_scope != cache_scope("a", "", "http://127.0.0.1:2", "ignored"), "intake scope");
            require(cache_scope("a", "http://127.0.0.1", "", "token-a") !=
                    cache_scope("a", "http://127.0.0.1", "", "token-b"), "token scope");
            QueueStore a(root / "a", "rum", QueueStreamKind::rum, quota, 1, 4096, 3600);
            require(a.enqueue("private-a\n").accepted, "enqueue");
            fs::create_directories(root / "b" / "rum" / "ready");
            const auto source = fs::directory_iterator(root / "a" / "rum" / "ready")->path();
            fs::copy_file(source, root / "b" / "rum" / "ready" / "copied.batch");
            QueueStore b(root / "b", "rum", QueueStreamKind::rum, quota, 1, 4096, 3600);
            require(!b.acquire(), "foreign batch delivered");

            // An explicit parent is not permission to adopt an old unscoped queue.
            const auto legacy = root / "rum" / "ready" / "legacy.batch";
            fs::create_directories(legacy.parent_path());
            { std::ofstream output(legacy); output << "unknown-old-owner"; }
            const auto a_root = scoped_queue_path(root, a_scope);
            const auto b_scope = cache_scope("a", "", "http://127.0.0.1:2", "");
            const auto b_root = scoped_queue_path(root, b_scope);
            auto a_quota = std::make_shared<CacheQuota>(a_root, 1024 * 1024, 64);
            auto b_quota = std::make_shared<CacheQuota>(b_root, 1024 * 1024, 64);
            for (const auto kind : {QueueStreamKind::rum, QueueStreamKind::log, QueueStreamKind::replay}) {
                const auto stream = std::to_string(static_cast<int>(kind));
                const bool replay = kind == QueueStreamKind::replay;
                QueueStore first(a_root, stream, kind, a_quota, 1, 4096, 3600, false, replay, {}, a_scope);
                QueueStore other(b_root, stream, kind, b_quota, 1, 4096, 3600, false, replay, {}, b_scope);
                require(!first.acquire(), "adopted old unscoped cache");
                require(first.enqueue("private-stream-a\n").accepted, "stream enqueue");
                require(!other.acquire(), "stream leaked to different intake");
                const auto owned = first.acquire();
                require(bool(owned), "original stream cannot acquire");
                first.complete(owned.lease_id);
            }
            require(fs::exists(legacy) && fs::file_size(legacy) == 17, "legacy cache was changed");
            require(cache_digest("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "SHA256 empty vector");
            require(a_scope == cache_scope("a", "", "http://127.0.0.1:1", "other-unused-token"), "unused datakit token changed scope");
            require(cache_scope("a", "http://127.0.0.1", "unused-a", "token") ==
                cache_scope("a", "http://127.0.0.1", "unused-b", "token"), "wrong transport precedence");
        }
        fs::remove_all(root);
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
