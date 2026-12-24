#include "queue_store.h"

#include <array>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#if defined(_WIN32)
#include <process.h>
#endif

using guance::rum::CacheQuota;
using guance::rum::QueueStore;
using guance::rum::QueueStreamKind;

namespace {

std::filesystem::path unique_cache_directory() {
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::temp_directory_path() /
        ("guance-native-batch-queue-" + std::to_string(suffix));
}

bool testPersistenceRecovery(const std::filesystem::path& root, bool blockRename) {
    auto quota = std::make_shared<CacheQuota>(root, 64 * 1024, 2);
    bool writable = false;
    QueueStore queue(root, "rum", QueueStreamKind::rum, quota, 1, 4096, 3600, true, false,
        [&](const auto&) { return blockRename || writable; });
    const auto ready = root / "rum" / "ready";
    if (blockRename) std::filesystem::remove(ready);
    for (const auto* line : {"first\n", "second\n"}) {
        const auto result = queue.enqueue(line);
        if (!result.accepted || !result.persistence_failed || result.batch_became_ready) return false;
    }
    if (queue.acquire() || quota->file_count() != 2) return false;
    if (blockRename) std::filesystem::create_directory(ready);
    writable = true;
    std::set<std::string> recovered;
    while (auto batch = queue.acquire()) {
        if (batch.lines.size() != 1 || !recovered.insert(batch.lines.front()).second) return false;
        queue.complete(batch.lease_id);
    }
    std::cout << "recovered=" << recovered.size() << " files=" << quota->file_count() << '\n';
    const auto next = queue.enqueue("third\n");
    auto third = queue.acquire();
    return recovered == std::set<std::string>{"first\n", "second\n"} &&
           next.batch_became_ready && third && third.lines.front() == "third\n";
}

bool testMissingLease(const std::filesystem::path& root) {
    auto quota = std::make_shared<CacheQuota>(root, 64 * 1024, 1);
    QueueStore queue(root, "rum", QueueStreamKind::rum, quota, 1, 4096, 3600, true);
    if (!queue.enqueue("first\n").batch_became_ready) return false;
    const auto lease = queue.acquire();
    if (!lease || !std::filesystem::remove(lease.lease_id)) return false;
    queue.abandon(lease.lease_id);
    queue.abandon(lease.lease_id);
    std::cout << "after missing lease files=" << quota->file_count() << " bytes=" << quota->allocated_bytes() << '\n';
    return quota->file_count() == 0 && quota->allocated_bytes() == 0 && queue.enqueue("second\n").accepted;
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2) {
        const auto root = unique_cache_directory();
        const std::string scenario(argv[1]);
        const bool ok = scenario == "missing" ? testMissingLease(root) : testPersistenceRecovery(root, scenario == "rename");
        std::filesystem::remove_all(root);
        return ok ? 0 : 1;
    }
    if (argc == 3 && std::string(argv[1]) == "--write-flushed-active") {
        const std::filesystem::path child_root(argv[2]);
        auto child_quota = std::make_shared<CacheQuota>(child_root, 64 * 1024, 8);
        auto* queue = new QueueStore(
            child_root,
            "crash-flushed",
            QueueStreamKind::rum,
            child_quota,
            50,
            4096,
            3600);
        const auto outcome = queue->enqueue("flushed-before-crash\n");
        assert(outcome.accepted);
        assert(!outcome.batch_became_ready);
        assert(queue->flush_if_older(0));
        std::_Exit(0);
    }

    const auto root = unique_cache_directory();
    auto quota = std::make_shared<CacheQuota>(root, 64 * 1024, 8);

    {
        QueueStore queue(root, "rum", QueueStreamKind::rum, quota, 2, 4096, 3600);
        const auto first = queue.enqueue("first\n");
        assert(first.accepted);
        assert(!first.batch_became_ready);
        const auto second = queue.enqueue("second\n");
        assert(second.accepted);
        assert(second.batch_became_ready);

        auto first_lease = queue.acquire();
        assert(first_lease);
        assert(first_lease.lines.size() == 2);
        assert(first_lease.lines[0] == "first\n");
        assert(first_lease.lines[1] == "second\n");

        queue.abandon(first_lease.lease_id);
        auto retried_lease = queue.acquire();
        assert(retried_lease);
        assert(retried_lease.lines == first_lease.lines);
        queue.complete(retried_lease.lease_id);
        assert(!queue.acquire());
    }

    {
        QueueStore queue(root, "timed", QueueStreamKind::rum, quota, 50, 4096, 3600);
        const auto outcome = queue.enqueue("timed-seal\n");
        assert(outcome.accepted);
        assert(!outcome.batch_became_ready);
        assert(!queue.flush_if_older(60'000));
        assert(queue.flush_if_older(0));
        assert(!queue.flush_if_older(0));
        assert(!queue.acquire());
        assert(!queue.seal_if_older(60'000));
        assert(queue.seal_if_older(0));
        const auto lease = queue.acquire();
        assert(lease);
        assert(lease.lines.front() == "timed-seal\n");
        queue.complete(lease.lease_id);
    }

    {
        QueueStore queue(root, "wake-count", QueueStreamKind::rum, quota, 50, 4096, 3600);
        for (int index = 0; index < 49; ++index) {
            const auto outcome = queue.enqueue("event-" + std::to_string(index) + "\n");
            assert(outcome.accepted);
            assert(!outcome.batch_became_ready);
        }
        const auto ready = queue.enqueue("event-49\n");
        assert(ready.accepted);
        assert(ready.batch_became_ready);
        const auto lease = queue.acquire();
        assert(lease);
        queue.complete(lease.lease_id);
    }

    {
        QueueStore queue(root, "size-seal", QueueStreamKind::rum, quota, 50, 9, 3600);
        const auto first = queue.enqueue("first\n");
        assert(first.accepted);
        assert(!first.batch_became_ready);
        const auto second = queue.enqueue("two\n");
        assert(second.accepted);
        assert(second.batch_became_ready);
        auto first_batch = queue.acquire();
        assert(first_batch);
        assert(first_batch.lines.size() == 1);
        assert(first_batch.lines.front() == "first\n");
        queue.complete(first_batch.lease_id);
        assert(queue.seal());
        const auto second_batch = queue.acquire();
        assert(second_batch);
        assert(second_batch.lines.size() == 1);
        assert(second_batch.lines.front() == "two\n");
        queue.complete(second_batch.lease_id);
    }

    {
#if defined(_WIN32)
        const auto executable = std::filesystem::absolute(argv[0]).wstring();
        const auto child_root = root.wstring();
        const auto child_exit_code = _wspawnl(
            _P_WAIT,
            executable.c_str(),
            executable.c_str(),
            L"--write-flushed-active",
            child_root.c_str(),
            static_cast<const wchar_t*>(nullptr));
#else
        const auto executable = std::filesystem::absolute(argv[0]).string();
        const auto command = "\"" + executable + "\" --write-flushed-active \"" + root.string() + "\"";
        const auto child_exit_code = std::system(command.c_str());
#endif
        assert(child_exit_code == 0);
        QueueStore recovered(root, "crash-flushed", QueueStreamKind::rum, quota, 50, 4096, 3600);
        const auto lease = recovered.acquire();
        assert(lease);
        assert(lease.lines.size() == 1);
        assert(lease.lines.front() == "flushed-before-crash\n");
        recovered.complete(lease.lease_id);
    }

    {
        const auto abandoned_owner = root / "partial-line" / "owners" / "synthetic-owner";
        const auto active = abandoned_owner / "active";
        std::error_code ec;
        std::filesystem::create_directories(active, ec);
        assert(!ec);
        // Interrupted payloads are recoverable only with a valid ownership header.
        std::array<char, 256> incomplete_header{};
        {
            QueueStore writer(root, "partial-line", QueueStreamKind::rum, quota, 1, 4096, 3600);
            assert(writer.enqueue("header-source\n"));
            const auto seed = writer.acquire();
            std::ifstream input(seed.lease_id, std::ios::binary);
            input.read(incomplete_header.data(), incomplete_header.size());
            input.close();
            writer.complete(seed.lease_id);
        }
        std::ofstream(abandoned_owner / "owner.lock").close();
        std::ofstream file(active / "interrupted.tmp", std::ios::binary | std::ios::trunc);
        file.write(incomplete_header.data(), static_cast<std::streamsize>(incomplete_header.size()));
        file << "complete\npartial";
        file.close();
        assert(file);

        QueueStore recovered(root, "partial-line", QueueStreamKind::rum, quota, 50, 4096, 3600);
        const auto lease = recovered.acquire();
        assert(lease);
        assert(lease.lines.size() == 1);
        assert(lease.lines.front() == "complete\n");
        recovered.complete(lease.lease_id);
    }

    {
        QueueStore queue(root, "rum", QueueStreamKind::rum, quota, 1, 4096, 3600);
        assert(queue.enqueue("recover-after-crash\n"));
        const auto interrupted_lease = queue.acquire();
        assert(interrupted_lease);
    }
    {
        QueueStore recovered(root, "rum", QueueStreamKind::rum, quota, 1, 4096, 3600);
        const auto lease = recovered.acquire();
        assert(lease);
        assert(lease.lines.front() == "recover-after-crash\n");
        recovered.complete(lease.lease_id);
    }

    {
        QueueStore queue(root, "rum", QueueStreamKind::rum, quota, 1, 4096, 3600);
        assert(queue.enqueue("checksum\n"));
        const auto ready = root / "rum" / "ready";
        const auto path = std::filesystem::directory_iterator(ready)->path();
        std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
        file.seekg(-1, std::ios::end);
        char value = 0;
        file.read(&value, 1);
        value ^= 0x7f;
        file.seekp(-1, std::ios::end);
        file.write(&value, 1);
        file.close();
        assert(!queue.acquire());
    }

    {
        auto limited_quota = std::make_shared<CacheQuota>(root, 64 * 1024, 2);
        QueueStore rum(root, "rum", QueueStreamKind::rum, limited_quota, 1, 4096, 3600);
        QueueStore logs(root, "logs", QueueStreamKind::log, limited_quota, 1, 4096, 3600);
        assert(rum.enqueue("rum-1\n"));
        assert(logs.enqueue("log-1\n"));
        assert(rum.enqueue("rum-2\n"));
        assert(limited_quota->file_count() == 2);
        assert(limited_quota->allocated_bytes() <= 64 * 1024);
    }

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    return 0;
}
