#pragma once
#include "guance_diagnostics_bridge.h"
#include "diagnostics_files.h"
#include <sstream>
#include <locale>
namespace guance::diagnostics {
inline const char* channel_name(uint32_t channel) {
    constexpr const char* names[] = {"rum", "log", "replay"};
    return channel < GUANCE_DIAGNOSTICS_CHANNEL_COUNT ? names[channel] : "other";
}
inline const char* phase_name(uint32_t phase) { return phase == GUANCE_DIAGNOSTICS_MEASURED ? "measured" : "drain"; }
inline std::string summary_json(const std::string& id, const guance_diagnostics_bridge_snapshot& snapshot,
    uint64_t details_written, uint64_t details_omitted, uint64_t io_errors) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    const auto process_id =
#if defined(_WIN32)
        static_cast<uint64_t>(GetCurrentProcessId());
#else
        static_cast<uint64_t>(getpid());
#endif
    out << "{\"schema_version\":1,\"platform\":\"windows\",\"implementation\":\"native\",\"measurement_contract\":\"windows-native-submitted-body-v1\",\"session_id\":" << json_quote(id)
        << ",\"process_scope\":\"caller_process_native_sdk\",\"process_id\":" << process_id
        << ",\"state\":\"" << (snapshot.stopped ? "stopped" : "active") << "\",\"started_ms\":" << snapshot.started_unix_ms
        << ",\"elapsed_ns\":" << snapshot.elapsed_ns << ",\"duration_ms\":" << snapshot.elapsed_ns / 1000000
        << ",\"incomplete\":" << (snapshot.unfinished || io_errors || details_omitted || snapshot.queue_omitted || !snapshot.stopped ? "true" : "false")
        << ",\"in_flight_uploads\":" << snapshot.unfinished << ",\"detail_records\":" << details_written
        << ",\"detail_records_omitted\":" << details_omitted + snapshot.queue_omitted << ",\"io_errors\":" << io_errors
        << ",\"records\":" << details_written << ",\"omitted_records\":" << details_omitted + snapshot.queue_omitted
        << ",\"last_error\":" << (io_errors ? "\"diagnostic_io_failure\"" : "null")
        << ",\"byte_source\":\"encoded_body_submitted\",\"request_body_bytes\":null,\"response_body_bytes\":null,\"peak_bytes_per_second\":null"
        << ",\"phase_attribution\":\"attempt_start\",\"phase_duration_ns\":{\"measured\":" << snapshot.phase_duration_ns[0]
        << ",\"drain\":" << snapshot.phase_duration_ns[1]
        << "},\"transport_redirects\":\"folded_into_invocation_unmeasured\",\"counters\":{";
    bool first = true;
    const auto counter = [&](const std::string& key, uint64_t value) { if (!first) out << ','; first = false; out << json_quote(key) << ':' << value; };
    const auto counters = [&](const std::string& prefix, const guance_diagnostics_totals& total) {
        counter(prefix + "upload_start.observations", total.started); counter(prefix + "upload_end.observations", total.completed);
        counter(prefix + "upload_end.success", total.succeeded); counter(prefix + "upload_end.http_failure", total.http_failed);
        counter(prefix + "upload_end.transport_failure", total.transport_failed); counter(prefix + "upload_end.retryable", total.retryable);
        counter(prefix + "retry_executed.observations", total.retried);
        counter(prefix + "upload_end.logical_body_bytes", total.logical_body_bytes); counter(prefix + "upload_end.logical_body_bytes.samples", total.completed);
        counter(prefix + "upload_end.submitted_body_bytes", total.encoded_body_submitted_bytes); counter(prefix + "upload_end.submitted_body_bytes.samples", total.encoded_body_available_attempts);
        counter(prefix + "upload_end.duration_ns", total.duration_ns); counter(prefix + "upload_end.duration_ns.samples", total.completed);
    };
    for (uint32_t channel = 0; channel < GUANCE_DIAGNOSTICS_CHANNEL_COUNT; ++channel) {
        guance_diagnostics_totals all{};
        for (uint32_t phase = 0; phase < GUANCE_DIAGNOSTICS_PHASE_COUNT; ++phase) {
            const auto& source = snapshot.totals[phase * GUANCE_DIAGNOSTICS_CHANNEL_COUNT + channel];
            all.started += source.started; all.completed += source.completed; all.succeeded += source.succeeded;
            all.http_failed += source.http_failed; all.transport_failed += source.transport_failed; all.retryable += source.retryable;
            all.retried += source.retried; all.logical_body_bytes += source.logical_body_bytes;
            all.encoded_body_submitted_bytes += source.encoded_body_submitted_bytes; all.encoded_body_available_attempts += source.encoded_body_available_attempts; all.duration_ns += source.duration_ns;
            counters(std::string(phase_name(phase)) + "." + channel_name(channel) + ".", source);
        }
        counters(std::string(channel_name(channel)) + ".", all);
    }
    out << "}}"; return out.str();
}
inline std::string event_json(const std::string& id, int64_t started_ms, const guance_diagnostics_attempt& event) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "{\"schema_version\":1,\"session_id\":" << json_quote(id) << ",\"event_type\":\"upload_end\",\"channel\":" << json_quote(channel_name(event.channel))
        << ",\"phase\":" << json_quote(phase_name(event.phase)) << ",\"attempt_id\":" << event.attempt_id
        << ",\"time_ms\":" << started_ms + (event.started_offset_ns + event.duration_ns) / 1000000
        << ",\"started_offset_ns\":" << event.started_offset_ns << ",\"duration_ns\":" << event.duration_ns
        << ",\"logical_body_bytes\":" << event.logical_body_bytes << ",\"submitted_body_bytes\":";
    if (event.encoded_body_submitted_bytes < 0) out << "null"; else out << event.encoded_body_submitted_bytes;
    out << ",\"request_body_bytes\":null,\"response_body_bytes\":null,\"byte_source\":\"encoded_body_submitted\",\"byte_availability\":"
        << json_quote(event.encoded_body_submitted_bytes < 0 ? "unavailable" : "submitted_only")
        << ",\"http_status\":";
    if (event.http_status <= 0) out << "null"; else out << event.http_status;
    out << ",\"transport_error\":" << event.transport_error
        << ",\"outcome\":" << json_quote(event.outcome == GUANCE_DIAGNOSTICS_SUCCESS ? "success" : event.outcome == GUANCE_DIAGNOSTICS_HTTP_FAILURE ? "http_failure" : "transport_failure")
        << ",\"retry_index\":" << event.retry_index << ",\"retryable\":" << (event.retryable ? "true" : "false") << '}';
    return out.str();
}
}
