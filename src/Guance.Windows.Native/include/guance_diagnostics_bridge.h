#pragma once

/* Internal, versioned pull ABI for the optional diagnostics collector. No caller
 * callbacks or caller-owned memory are retained by the SDK. Not a telemetry API. */
#include "guance_sdk.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GUANCE_DIAGNOSTICS_BRIDGE_VERSION 1u
#define GUANCE_DIAGNOSTICS_CHANNEL_COUNT 3u
#define GUANCE_DIAGNOSTICS_PHASE_COUNT 2u
enum guance_diagnostics_channel { GUANCE_DIAGNOSTICS_RUM = 0, GUANCE_DIAGNOSTICS_LOG = 1, GUANCE_DIAGNOSTICS_REPLAY = 2 };
enum guance_diagnostics_phase { GUANCE_DIAGNOSTICS_MEASURED = 0, GUANCE_DIAGNOSTICS_DRAIN = 1 };
enum guance_diagnostics_outcome { GUANCE_DIAGNOSTICS_SUCCESS = 0, GUANCE_DIAGNOSTICS_HTTP_FAILURE = 1, GUANCE_DIAGNOSTICS_TRANSPORT_FAILURE = 2 };

typedef struct guance_diagnostics_attempt {
    uint32_t struct_size;
    uint32_t version;
    uint64_t attempt_id;
    int64_t started_offset_ns;
    int64_t duration_ns;
    int64_t logical_body_bytes;
    int64_t encoded_body_submitted_bytes; /* -1 unavailable; never wire bytes. */
    uint32_t channel;
    uint32_t phase; /* Phase at attempt start, including a completion after a marker. */
    uint32_t outcome;
    uint32_t retry_index; /* SDK retries actually executed, zero for initial attempt. */
    int32_t http_status;
    int32_t transport_error;
    uint32_t retryable;
    uint32_t reserved;
} guance_diagnostics_attempt;

typedef struct guance_diagnostics_totals {
    uint64_t started;
    uint64_t completed;
    uint64_t succeeded;
    uint64_t http_failed;
    uint64_t transport_failed;
    uint64_t retryable;
    uint64_t retried;
    uint64_t logical_body_bytes;
    uint64_t encoded_body_submitted_bytes;
    uint64_t encoded_body_available_attempts;
    uint64_t duration_ns;
} guance_diagnostics_totals;

typedef struct guance_diagnostics_bridge_snapshot {
    uint32_t struct_size;
    uint32_t version;
    uint64_t session_token;
    int64_t started_unix_ms;
    int64_t elapsed_ns;
    uint64_t unfinished;
    uint64_t queue_omitted;
    uint32_t stopped;
    uint32_t phase;
    int64_t phase_duration_ns[GUANCE_DIAGNOSTICS_PHASE_COUNT];
    /* Index = phase * CHANNEL_COUNT + channel. */
    guance_diagnostics_totals totals[GUANCE_DIAGNOSTICS_CHANNEL_COUNT * GUANCE_DIAGNOSTICS_PHASE_COUNT];
} guance_diagnostics_bridge_snapshot;

/* One owner per process. Stop freezes totals, pending count and detail queue.
 * Release after draining. A late completion is discarded against its old owner.
 * Each call returns 1 on success, 0 on invalid state/arguments/allocation failure. */
GUANCE_WINDOWS_NATIVE_EXPORT int guance_diagnostics_bridge_start(uint32_t queue_capacity, uint64_t* token);
GUANCE_WINDOWS_NATIVE_EXPORT int guance_diagnostics_bridge_set_phase(uint64_t token, uint32_t phase);
GUANCE_WINDOWS_NATIVE_EXPORT int guance_diagnostics_bridge_stop(uint64_t token);
GUANCE_WINDOWS_NATIVE_EXPORT int guance_diagnostics_bridge_snapshot_get(uint64_t token, guance_diagnostics_bridge_snapshot* snapshot);
GUANCE_WINDOWS_NATIVE_EXPORT int guance_diagnostics_bridge_poll(uint64_t token, guance_diagnostics_attempt* attempts, uint32_t capacity, uint32_t event_size, uint32_t version, uint32_t* count);
GUANCE_WINDOWS_NATIVE_EXPORT int guance_diagnostics_bridge_release(uint64_t token);

#ifdef __cplusplus
}
#endif
