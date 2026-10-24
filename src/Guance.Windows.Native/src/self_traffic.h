#pragma once
#include "guance_diagnostics_bridge.h"
#include <memory>

namespace guance::rum {
struct TrafficObservation;
class TrafficAttempt {
public:
    TrafficAttempt(uint32_t channel, uint32_t retry_index, int64_t logical_bytes) noexcept;
    ~TrafficAttempt();
    TrafficAttempt(const TrafficAttempt&) = delete;
    TrafficAttempt& operator=(const TrafficAttempt&) = delete;
    void submitted(int64_t bytes) noexcept { event_.encoded_body_submitted_bytes = bytes; }
    void complete(int status, int error, bool retryable) noexcept;
private:
    std::shared_ptr<TrafficObservation> owner_;
    guance_diagnostics_attempt event_{};
    int64_t started_ns_ = 0;
};
}
