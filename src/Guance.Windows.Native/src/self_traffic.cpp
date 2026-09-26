#include "self_traffic.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>

namespace guance::rum {
namespace {
int64_t monotonic_ns() noexcept {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
std::atomic<bool> enabled{false};
std::shared_ptr<TrafficObservation> active;
std::shared_ptr<TrafficObservation> retained;
std::mutex control_mutex;
uint64_t next_token = 0;
}

struct TrafficObservation {
    std::mutex mutex;
    guance_diagnostics_bridge_snapshot snapshot{};
    int64_t started_ns = 0;
    int64_t phase_started_ns = 0;
    uint64_t next_attempt = 0;
    uint32_t capacity = 0;
    std::deque<guance_diagnostics_attempt> events;
};

TrafficAttempt::TrafficAttempt(uint32_t channel, uint32_t retry_index, int64_t logical_bytes) noexcept {
    if (!enabled.load(std::memory_order_acquire)) return;
    try {
        auto owner = std::atomic_load(&active);
        if (!owner || channel >= GUANCE_DIAGNOSTICS_CHANNEL_COUNT) return;
        std::lock_guard lock(owner->mutex);
        if (owner->snapshot.stopped) return;
        owner_ = std::move(owner);
        started_ns_ = monotonic_ns();
        event_.struct_size = sizeof(event_);
        event_.version = GUANCE_DIAGNOSTICS_BRIDGE_VERSION;
        event_.attempt_id = ++owner_->next_attempt;
        event_.started_offset_ns = started_ns_ - owner_->started_ns;
        event_.logical_body_bytes = std::max<int64_t>(0, logical_bytes);
        event_.encoded_body_submitted_bytes = -1;
        event_.channel = channel;
        event_.phase = owner_->snapshot.phase;
        event_.retry_index = retry_index;
        auto& total = owner_->snapshot.totals[event_.phase * GUANCE_DIAGNOSTICS_CHANNEL_COUNT + channel];
        ++total.started;
        if (retry_index > 0) ++total.retried;
        ++owner_->snapshot.unfinished;
    } catch (...) { owner_.reset(); }
}

TrafficAttempt::~TrafficAttempt() { complete(0, 0, true); }

void TrafficAttempt::complete(int status, int error, bool retryable) noexcept {
    auto owner = std::move(owner_);
    if (!owner) return;
    try {
        std::lock_guard lock(owner->mutex);
        if (owner->snapshot.stopped) return;
        event_.duration_ns = std::max<int64_t>(0, monotonic_ns() - started_ns_);
        event_.http_status = status;
        event_.transport_error = error;
        event_.retryable = retryable ? 1u : 0u;
        event_.outcome = error != 0 || status == 0 ? GUANCE_DIAGNOSTICS_TRANSPORT_FAILURE
            : status >= 200 && status < 300 ? GUANCE_DIAGNOSTICS_SUCCESS : GUANCE_DIAGNOSTICS_HTTP_FAILURE;
        auto& total = owner->snapshot.totals[event_.phase * GUANCE_DIAGNOSTICS_CHANNEL_COUNT + event_.channel];
        --owner->snapshot.unfinished;
        ++total.completed;
        if (event_.outcome == GUANCE_DIAGNOSTICS_SUCCESS) ++total.succeeded;
        else if (event_.outcome == GUANCE_DIAGNOSTICS_HTTP_FAILURE) ++total.http_failed;
        else ++total.transport_failed;
        if (retryable) ++total.retryable;
        total.logical_body_bytes += static_cast<uint64_t>(event_.logical_body_bytes);
        total.duration_ns += static_cast<uint64_t>(event_.duration_ns);
        if (event_.encoded_body_submitted_bytes >= 0) {
            ++total.encoded_body_available_attempts;
            total.encoded_body_submitted_bytes += static_cast<uint64_t>(event_.encoded_body_submitted_bytes);
        }
        if (owner->events.size() >= owner->capacity) ++owner->snapshot.queue_omitted;
        else {
            try { owner->events.push_back(event_); }
            catch (...) { ++owner->snapshot.queue_omitted; }
        }
    } catch (...) { /* Observation must never break business upload. */ }
}

std::shared_ptr<TrafficObservation> find_observation(uint64_t token) {
    std::lock_guard lock(control_mutex);
    return retained && retained->snapshot.session_token == token ? retained : nullptr;
}
}

extern "C" {
int guance_diagnostics_bridge_start(uint32_t capacity, uint64_t* token) {
    if (!token || capacity == 0 || capacity > 65536) return 0;
    try {
        std::lock_guard lock(guance::rum::control_mutex);
        if (guance::rum::retained) return 0;
        auto state = std::make_shared<guance::rum::TrafficObservation>();
        state->capacity = capacity;
        state->started_ns = guance::rum::monotonic_ns();
        state->phase_started_ns = state->started_ns;
        state->snapshot.struct_size = sizeof(state->snapshot);
        state->snapshot.version = GUANCE_DIAGNOSTICS_BRIDGE_VERSION;
        state->snapshot.session_token = ++guance::rum::next_token;
        state->snapshot.started_unix_ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        guance::rum::retained = state;
        std::atomic_store(&guance::rum::active, state);
        guance::rum::enabled.store(true, std::memory_order_release);
        *token = state->snapshot.session_token;
        return 1;
    } catch (...) { return 0; }
}
int guance_diagnostics_bridge_set_phase(uint64_t token, uint32_t phase) {
    if (phase >= GUANCE_DIAGNOSTICS_PHASE_COUNT) return 0;
    try {
        auto state = guance::rum::find_observation(token);
        if (!state) return 0;
        std::lock_guard lock(state->mutex);
        if (state->snapshot.stopped) return 0;
        const auto now = guance::rum::monotonic_ns();
        state->snapshot.phase_duration_ns[state->snapshot.phase] += now - state->phase_started_ns;
        state->phase_started_ns = now;
        state->snapshot.phase = phase;
        return 1;
    } catch (...) { return 0; }
}
int guance_diagnostics_bridge_stop(uint64_t token) {
    try {
        std::lock_guard control(guance::rum::control_mutex);
        auto state = guance::rum::retained;
        if (!state || state->snapshot.session_token != token) return 0;
        guance::rum::enabled.store(false, std::memory_order_release);
        std::atomic_store(&guance::rum::active, std::shared_ptr<guance::rum::TrafficObservation>{});
        std::lock_guard lock(state->mutex);
        if (!state->snapshot.stopped) {
            const auto now = guance::rum::monotonic_ns();
            state->snapshot.phase_duration_ns[state->snapshot.phase] += now - state->phase_started_ns;
            state->snapshot.stopped = 1;
            state->snapshot.elapsed_ns = now - state->started_ns;
        }
        return 1;
    } catch (...) { return 0; }
}
int guance_diagnostics_bridge_snapshot_get(uint64_t token, guance_diagnostics_bridge_snapshot* snapshot) {
    if (!snapshot || snapshot->struct_size < sizeof(*snapshot) || snapshot->version != GUANCE_DIAGNOSTICS_BRIDGE_VERSION) return 0;
    try {
        auto state = guance::rum::find_observation(token);
        if (!state) return 0;
        std::lock_guard lock(state->mutex);
        *snapshot = state->snapshot;
        if (!snapshot->stopped) {
            const auto now = guance::rum::monotonic_ns();
            snapshot->elapsed_ns = now - state->started_ns;
            snapshot->phase_duration_ns[snapshot->phase] += now - state->phase_started_ns;
        }
        return 1;
    } catch (...) { return 0; }
}
int guance_diagnostics_bridge_poll(uint64_t token, guance_diagnostics_attempt* events, uint32_t capacity, uint32_t event_size, uint32_t version, uint32_t* count) {
    if (!count || (capacity > 0 && !events) || event_size != sizeof(guance_diagnostics_attempt) || version != GUANCE_DIAGNOSTICS_BRIDGE_VERSION) return 0;
    try {
        auto state = guance::rum::find_observation(token);
        if (!state) return 0;
        std::lock_guard lock(state->mutex);
        *count = 0;
        while (*count < capacity && !state->events.empty()) {
            events[(*count)++] = state->events.front();
            state->events.pop_front();
        }
        return 1;
    } catch (...) { return 0; }
}
int guance_diagnostics_bridge_release(uint64_t token) {
    try {
        std::lock_guard control(guance::rum::control_mutex);
        if (!guance::rum::retained || guance::rum::retained->snapshot.session_token != token) return 0;
        auto state = guance::rum::retained;
        std::lock_guard lock(state->mutex);
        if (!state->snapshot.stopped) return 0;
        guance::rum::retained.reset();
        return 1;
    } catch (...) { return 0; }
}
}
