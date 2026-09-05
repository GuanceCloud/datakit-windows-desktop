#include "queue_store.h"
#include "cache_namespace.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace guance::rum;
namespace fs = std::filesystem;

void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }

int main(int argc, char** argv) {
    try {
        const auto root = fs::temp_directory_path() / ("guance-ownership-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        auto quota = std::make_shared<CacheQuota>(root, 1024 * 1024, 64);
        {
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
        }
        fs::remove_all(root);
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}

