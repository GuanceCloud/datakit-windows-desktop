#include "async_persistence.h"
#include "queue_store.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <future>
#include <mutex>
#include <string>
#include <vector>

using guance::rum::AsyncIngressLimits;
using guance::rum::AsyncPersistence;
using guance::rum::AsyncQueueStream;
using guance::rum::CacheQuota;
using guance::rum::QueueStore;
using guance::rum::QueueStreamKind;

namespace {

std::filesystem::path unique_cache_directory(const char* name) {
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::temp_directory_path() /
        (std::string("guance-native-async-") + name + "-" + std::to_string(suffix));
}

struct BlockingFlush {
    std::mutex mutex;
    std::condition_variable cv;
    bool entered = false;
    bool released = false;

    bool operator()(const std::filesystem::path&) {
        std::unique_lock lock(mutex);
        entered = true;
        cv.notify_all();
        cv.wait(lock, [this] { return released; });
        return true;
    }

    void wait_until_entered() {
        std::unique_lock lock(mutex);
        assert(cv.wait_for(lock, std::chrono::seconds(5), [this] { return entered; }));
    }

    void release() {
        std::lock_guard lock(mutex);
        released = true;
        cv.notify_all();
    }
};

std::vector<std::string> drain(QueueStore& store) {
    std::vector<std::string> lines;
    while (auto batch = store.acquire()) {
        lines.insert(lines.end(), batch.lines.begin(), batch.lines.end());
        store.complete(batch.lease_id);
    }
    return lines;
}

} // namespace

int main() {
    const auto invalid_record_root = unique_cache_directory("invalid-record");
    {
        const auto& root = invalid_record_root;
        auto quota = std::make_shared<CacheQuota>(root, 1024 * 1024, 64);
        QueueStore rum(root, "rum", QueueStreamKind::rum, quota, 50, 4096, 3600);
        QueueStore logs(root, "logs", QueueStreamKind::log, quota, 50, 4096, 3600);
        std::atomic<std::size_t> rum_failures{0}, log_failures{0};
        AsyncPersistence persistence(
            rum, logs, AsyncIngressLimits{8, 32768, 4096}, AsyncIngressLimits{8, 32768, 4096},
            1000, 15000, {}, [&](AsyncQueueStream stream, std::size_t count) {
                (stream == AsyncQueueStream::rum ? rum_failures : log_failures).fetch_add(count);
            });
        for (const auto stream : {AsyncQueueStream::rum, AsyncQueueStream::log}) {
            assert(persistence.enqueue(stream, "first\n"));
            assert(persistence.enqueue(stream, "invalid\ninjected\n"));
            assert(persistence.enqueue(stream, "last\n"));
        }
        persistence.flush();
        persistence.stop();
        assert(rum_failures == 1 && log_failures == 1);
        assert((drain(rum) == std::vector<std::string>{"first\n", "last\n"}));
        assert((drain(logs) == std::vector<std::string>{"first\n", "last\n"}));
    }
    // Release QueueStore owner locks before deleting the cache on Windows.
    std::filesystem::remove_all(invalid_record_root);

    {
        const auto root = unique_cache_directory("boundary");
        auto quota = std::make_shared<CacheQuota>(root, 1024 * 1024, 64);
        BlockingFlush blocking;
        QueueStore rum(
            root, "rum", QueueStreamKind::rum, quota, 1, 4096, 3600,
            false, false, [&blocking](const auto& path) { return blocking(path); });
        QueueStore logs(root, "logs", QueueStreamKind::log, quota, 1, 4096, 3600, true);
        AsyncPersistence persistence(
            rum, logs,
            AsyncIngressLimits{8, 32 * 1024, 4096},
            AsyncIngressLimits{8, 32 * 1024, 4096},
            1000, 15000);

        assert(persistence.enqueue(AsyncQueueStream::rum, "first\n"));
        blocking.wait_until_entered();
        assert(persistence.enqueue(AsyncQueueStream::rum, "second\n"));

        auto flush = std::async(std::launch::async, [&persistence] { persistence.flush(); });
        assert(flush.wait_for(std::chrono::milliseconds(30)) == std::future_status::timeout);
        blocking.release();
        assert(flush.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
        persistence.stop();

        const auto lines = drain(rum);
        assert((lines == std::vector<std::string>{"first\n", "second\n"}));
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }

    {
        const auto root = unique_cache_directory("bounded");
        auto quota = std::make_shared<CacheQuota>(root, 1024 * 1024, 64);
        BlockingFlush blocking;
        QueueStore rum(
            root, "rum", QueueStreamKind::rum, quota, 1, 4096, 3600,
            false, false, [&blocking](const auto& path) { return blocking(path); });
        QueueStore logs(root, "logs", QueueStreamKind::log, quota, 1, 4096, 3600, true);
        std::atomic<std::size_t> failures{0};
        AsyncPersistence persistence(
            rum, logs,
            AsyncIngressLimits{2, 4096, 4096},
            AsyncIngressLimits{2, 4096, 4096},
            1000, 15000,
            {},
            [&failures](AsyncQueueStream, std::size_t count) { failures.fetch_add(count); });

        assert(persistence.enqueue(AsyncQueueStream::rum, "rum-1\n"));
        blocking.wait_until_entered();
        assert(persistence.enqueue(AsyncQueueStream::rum, "rum-2\n"));
        assert(persistence.enqueue(AsyncQueueStream::rum, "rum-3\n"));
        const auto newest = persistence.enqueue(AsyncQueueStream::rum, "rum-4\n");
        assert(newest.accepted);
        assert(newest.discarded_oldest == 1);

        assert(persistence.enqueue(AsyncQueueStream::log, "log-1\n"));
        assert(persistence.enqueue(AsyncQueueStream::log, "log-2\n"));
        assert(!persistence.enqueue(AsyncQueueStream::log, "log-3\n"));

        blocking.release();
        persistence.flush();
        persistence.stop();
        assert(failures.load() == 1);
        assert((drain(rum) == std::vector<std::string>{"rum-1\n", "rum-3\n", "rum-4\n"}));
        assert((drain(logs) == std::vector<std::string>{"log-1\n", "log-2\n"}));
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }

    return 0;
}
