#pragma once

#include "queue_store.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <thread>

namespace guance::rum {

enum class AsyncQueueStream {
    rum,
    log,
};

struct AsyncIngressLimits {
    std::size_t max_records = 1;
    std::size_t max_bytes = 1;
    std::size_t max_item_bytes = 1;
};

struct AsyncEnqueueOutcome {
    bool accepted = false;
    std::size_t discarded_oldest = 0;

    explicit operator bool() const noexcept {
        return accepted;
    }
};

class AsyncPersistence {
public:
    using ReadyCallback = std::function<void()>;
    using FailureCallback = std::function<void(AsyncQueueStream, std::size_t)>;

    AsyncPersistence(
        QueueStore& rum_store,
        QueueStore& log_store,
        AsyncIngressLimits rum_limits,
        AsyncIngressLimits log_limits,
        int64_t active_flush_interval_ms,
        int64_t partial_batch_seal_ms,
        ReadyCallback ready_callback = {},
        FailureCallback failure_callback = {});
    ~AsyncPersistence();

    AsyncPersistence(const AsyncPersistence&) = delete;
    AsyncPersistence& operator=(const AsyncPersistence&) = delete;

    AsyncEnqueueOutcome enqueue(AsyncQueueStream stream, std::string line);
    void set_log_discard_new(bool discard_new);
    void flush();
    void stop_accepting();
    void stop();

private:
    struct Entry {
        uint64_t sequence = 0;
        std::string line;
    };

    struct StreamState {
        AsyncIngressLimits limits;
        std::deque<Entry> pending;
        std::size_t pending_bytes = 0;
        uint64_t accepted_sequence = 0;
        uint64_t completed_sequence = 0;
        std::set<uint64_t> completed_out_of_order;
    };

    struct FlushRequest {
        uint64_t generation = 0;
        uint64_t rum_target = 0;
        uint64_t log_target = 0;
    };

    StreamState& state_for(AsyncQueueStream stream);
    const StreamState& state_for(AsyncQueueStream stream) const;
    QueueStore& store_for(AsyncQueueStream stream) const;
    bool fits_locked(const StreamState& state, std::size_t bytes) const;
    bool pop_next_locked(AsyncQueueStream& stream, Entry& entry);
    void complete_locked(StreamState& state, uint64_t sequence);
    bool flush_request_ready_locked() const;
    void worker_loop();
    void report_failure(AsyncQueueStream stream, std::size_t count) const;
    void report_ready() const;

    QueueStore& rum_store_;
    QueueStore& log_store_;
    StreamState rum_;
    StreamState log_;
    int64_t active_flush_interval_ms_ = 1000;
    int64_t partial_batch_seal_ms_ = 15000;
    ReadyCallback ready_callback_;
    FailureCallback failure_callback_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<FlushRequest> flush_requests_;
    uint64_t next_flush_generation_ = 0;
    uint64_t completed_flush_generation_ = 0;
    bool log_discard_new_ = true;
    bool accepting_ = true;
    bool stopping_ = false;
    bool stopped_ = false;
    AsyncQueueStream next_stream_ = AsyncQueueStream::rum;
    std::thread worker_;
};

} // namespace guance::rum
