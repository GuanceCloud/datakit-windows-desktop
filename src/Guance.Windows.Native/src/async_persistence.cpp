#include "async_persistence.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace guance::rum {

namespace {

AsyncIngressLimits normalize_limits(AsyncIngressLimits limits) {
    limits.max_records = std::max<std::size_t>(1, limits.max_records);
    limits.max_bytes = std::max<std::size_t>(1, limits.max_bytes);
    limits.max_item_bytes = std::max<std::size_t>(1, limits.max_item_bytes);
    return limits;
}

} // namespace

AsyncPersistence::AsyncPersistence(
    QueueStore& rum_store,
    QueueStore& log_store,
    AsyncIngressLimits rum_limits,
    AsyncIngressLimits log_limits,
    int64_t active_flush_interval_ms,
    int64_t partial_batch_seal_ms,
    ReadyCallback ready_callback,
    FailureCallback failure_callback)
    : rum_store_(rum_store),
      log_store_(log_store),
      rum_{normalize_limits(rum_limits)},
      log_{normalize_limits(log_limits)},
      active_flush_interval_ms_(active_flush_interval_ms > 0 ? active_flush_interval_ms : 1000),
      partial_batch_seal_ms_(partial_batch_seal_ms > 0 ? partial_batch_seal_ms : 15000),
      ready_callback_(std::move(ready_callback)),
      failure_callback_(std::move(failure_callback)),
      worker_([this] { worker_loop(); }) {}

AsyncPersistence::~AsyncPersistence() {
    stop();
}

AsyncEnqueueOutcome AsyncPersistence::enqueue(AsyncQueueStream stream, std::string line) {
    const auto bytes = line.size();
    std::size_t discarded = 0;
    bool accepted = false;
    {
        std::lock_guard lock(mutex_);
        auto& state = state_for(stream);
        if (!accepting_ || line.empty() || bytes > state.limits.max_item_bytes ||
            bytes > state.limits.max_bytes) {
            return {};
        }

        const bool discard_new = stream == AsyncQueueStream::log && log_discard_new_;
        if (!discard_new) {
            while (!fits_locked(state, bytes) && !state.pending.empty()) {
                const auto sequence = state.pending.front().sequence;
                state.pending_bytes -= state.pending.front().line.size();
                state.pending.pop_front();
                complete_locked(state, sequence);
                ++discarded;
            }
        }
        if (fits_locked(state, bytes)) {
            const auto sequence = ++state.accepted_sequence;
            state.pending.push_back({sequence, std::move(line)});
            state.pending_bytes += bytes;
            accepted = true;
        }
    }

    if (discarded > 0) report_failure(stream, discarded);
    if (!accepted) return {};
    cv_.notify_one();
    return {true, discarded};
}

void AsyncPersistence::set_log_discard_new(bool discard_new) {
    std::lock_guard lock(mutex_);
    log_discard_new_ = discard_new;
}

void AsyncPersistence::flush() {
    std::unique_lock lock(mutex_);
    if (stopped_) return;
    const auto generation = ++next_flush_generation_;
    flush_requests_.push_back({
        generation,
        rum_.accepted_sequence,
        log_.accepted_sequence});
    cv_.notify_one();
    cv_.wait(lock, [this, generation] {
        return stopped_ || completed_flush_generation_ >= generation;
    });
}

void AsyncPersistence::stop_accepting() {
    std::lock_guard lock(mutex_);
    accepting_ = false;
}

void AsyncPersistence::stop() {
    {
        std::lock_guard lock(mutex_);
        if (stopped_) {
            if (worker_.joinable()) worker_.join();
            return;
        }
        accepting_ = false;
    }
    flush();
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

AsyncPersistence::StreamState& AsyncPersistence::state_for(AsyncQueueStream stream) {
    return stream == AsyncQueueStream::rum ? rum_ : log_;
}

const AsyncPersistence::StreamState& AsyncPersistence::state_for(AsyncQueueStream stream) const {
    return stream == AsyncQueueStream::rum ? rum_ : log_;
}

QueueStore& AsyncPersistence::store_for(AsyncQueueStream stream) const {
    return stream == AsyncQueueStream::rum ? rum_store_ : log_store_;
}

bool AsyncPersistence::fits_locked(const StreamState& state, std::size_t bytes) const {
    return state.pending.size() < state.limits.max_records &&
        bytes <= state.limits.max_bytes - state.pending_bytes;
}

bool AsyncPersistence::pop_next_locked(AsyncQueueStream& stream, Entry& entry) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        auto& state = state_for(next_stream_);
        if (!state.pending.empty()) {
            stream = next_stream_;
            entry = std::move(state.pending.front());
            state.pending_bytes -= entry.line.size();
            state.pending.pop_front();
            next_stream_ = stream == AsyncQueueStream::rum
                ? AsyncQueueStream::log
                : AsyncQueueStream::rum;
            return true;
        }
        next_stream_ = next_stream_ == AsyncQueueStream::rum
            ? AsyncQueueStream::log
            : AsyncQueueStream::rum;
    }
    return false;
}

void AsyncPersistence::complete_locked(StreamState& state, uint64_t sequence) {
    if (sequence <= state.completed_sequence) return;
    if (sequence == state.completed_sequence + 1) {
        state.completed_sequence = sequence;
        while (!state.completed_out_of_order.empty() &&
               *state.completed_out_of_order.begin() == state.completed_sequence + 1) {
            state.completed_sequence = *state.completed_out_of_order.begin();
            state.completed_out_of_order.erase(state.completed_out_of_order.begin());
        }
        return;
    }
    state.completed_out_of_order.insert(sequence);
}

bool AsyncPersistence::flush_request_ready_locked() const {
    if (flush_requests_.empty()) return false;
    const auto& request = flush_requests_.front();
    return rum_.completed_sequence >= request.rum_target &&
        log_.completed_sequence >= request.log_target;
}

void AsyncPersistence::worker_loop() {
    auto next_periodic = std::chrono::steady_clock::now() +
        std::chrono::milliseconds(active_flush_interval_ms_);
    std::unique_lock lock(mutex_);
    while (true) {
        const auto now = std::chrono::steady_clock::now();
        const bool force_flush = flush_request_ready_locked();
        const bool periodic_flush = now >= next_periodic;
        if (force_flush || periodic_flush) {
            lock.unlock();
            bool became_ready = false;
            if (force_flush) {
                became_ready = rum_store_.seal() || became_ready;
                became_ready = log_store_.seal() || became_ready;
            } else {
                rum_store_.flush_if_older(0);
                log_store_.flush_if_older(0);
                became_ready = rum_store_.seal_if_older(partial_batch_seal_ms_) || became_ready;
                became_ready = log_store_.seal_if_older(partial_batch_seal_ms_) || became_ready;
            }
            if (became_ready) report_ready();
            lock.lock();
            next_periodic = std::chrono::steady_clock::now() +
                std::chrono::milliseconds(active_flush_interval_ms_);
            if (force_flush && !flush_requests_.empty()) {
                completed_flush_generation_ = flush_requests_.front().generation;
                flush_requests_.pop_front();
                cv_.notify_all();
            }
            continue;
        }

        AsyncQueueStream stream{};
        Entry entry;
        if (pop_next_locked(stream, entry)) {
            lock.unlock();
            const auto outcome = store_for(stream).enqueue(entry.line);
            if (!outcome.accepted || outcome.persistence_failed) report_failure(stream, 1);
            if (outcome.batch_became_ready) report_ready();
            lock.lock();
            complete_locked(state_for(stream), entry.sequence);
            cv_.notify_all();
            continue;
        }

        if (stopping_ && flush_requests_.empty()) {
            stopped_ = true;
            cv_.notify_all();
            return;
        }

        cv_.wait_until(lock, next_periodic, [this] {
            return stopping_ || !rum_.pending.empty() || !log_.pending.empty() ||
                flush_request_ready_locked();
        });
    }
}

void AsyncPersistence::report_failure(AsyncQueueStream stream, std::size_t count) const {
    if (!failure_callback_) return;
    try {
        failure_callback_(stream, count);
    } catch (...) {
    }
}

void AsyncPersistence::report_ready() const {
    if (!ready_callback_) return;
    try {
        ready_callback_();
    } catch (...) {
    }
}

} // namespace guance::rum
