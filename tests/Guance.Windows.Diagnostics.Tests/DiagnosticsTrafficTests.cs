using System.Globalization;
using System.Text.Json.Nodes;
using Guance.Windows.Diagnostics;
using Xunit;

namespace Guance.Windows.Diagnostics.Tests;

public sealed class DiagnosticsTrafficTests
{
    [Theory]
    [InlineData("success", 200, 7)]
    [InlineData("http_error", 500, 0)]
    public void SuccessfulEventCountsExcludeFailedAttempts(string outcome, int status, int successful)
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root);
        var id = diagnostics.Start();
        var attempt = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("log", 7));
        CountBody(attempt.RequestBody, 30);
        attempt.Complete(outcome, status, status == 500);
        var summary = diagnostics.Stop();
        if (successful == 0) Assert.Null(summary["counters"]!["log.upload_end.successful_events"]);
        else Assert.Equal(successful, Counter(summary, "log.upload_end.successful_events"));
        Assert.Equal(1, Counter(summary, "log.upload_end.event_count.samples"));
        Assert.Equal("sdk_batch_attempt_v1", summary["event_count_contract"]!.GetValue<string>());
        var end = Assert.Single(diagnostics.Records(id), row => row["event_type"]!.GetValue<string>() == "upload_end");
        Assert.Equal(7, end["event_count"]!.GetValue<int>());
    }

    [Fact]
    public async Task DuplicateConcurrentCompletionIsAggregatedExactlyOnce()
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root);
        var id = diagnostics.Start();
        var attempt = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("rum"));
        CountBody(attempt.RequestBody, 1234);
        CountBody(attempt.ResponseBody, 57);

        await Task.WhenAll(Enumerable.Range(0, 40).Select(_ => Task.Run(() => attempt.Complete("success", 200, false))));
        var summary = diagnostics.Stop();

        Assert.Equal(1, Counter(summary, "rum.upload_start.observations"));
        Assert.Equal(1, Counter(summary, "rum.upload_end.observations"));
        Assert.Equal(1, Counter(summary, "rum.upload_end.success"));
        Assert.Equal(1234, Counter(summary, "rum.upload_end.request_body_bytes"));
        Assert.Equal(57, Counter(summary, "rum.upload_end.response_body_bytes"));
        Assert.Equal(0, Number(summary["in_flight_uploads"]));
        Assert.False(summary["incomplete"]!.GetValue<bool>());
        Assert.Equal(2, diagnostics.Records(id).Count);
        var end = Assert.Single(diagnostics.Records(id), row => row["event_type"]!.GetValue<string>() == "upload_end");
        Assert.Equal(id, end["session_id"]!.GetValue<string>());
        Assert.NotNull(end["attempt_id"]);
    }

    [Fact]
    public void StopFreezesOpenAttemptsAndLateCompletionCannotEnterANewSession()
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root);
        var firstId = diagnostics.Start();
        var old = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("log"));
        CountBody(old.RequestBody, 91);
        var first = diagnostics.Stop();
        var frozen = diagnostics.Summary(firstId).ToJsonString();

        Assert.Equal(1, Number(first["in_flight_uploads"]));
        Assert.True(first["incomplete"]!.GetValue<bool>());
        Assert.Null(SdkTrafficBridge.BeginAttempt("log"));

        var secondId = diagnostics.Start();
        old.Complete("success", 200, false);
        var current = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("rum"));
        CountBody(current.RequestBody, 7);
        current.Complete("success", 204, false);
        var second = diagnostics.Stop();

        Assert.NotEqual(firstId, secondId);
        Assert.Equal(frozen, diagnostics.Summary(firstId).ToJsonString());
        Assert.Null(second["counters"]!["log.upload_end.observations"]);
        Assert.Equal(7, Counter(second, "rum.upload_end.request_body_bytes"));
        Assert.Single(diagnostics.Records(firstId));
        Assert.All(diagnostics.Records(secondId), row => Assert.Equal(secondId, row["session_id"]!.GetValue<string>()));
    }

    [Fact]
    public void UnknownBodyBytesStayUnavailableButAnObservedEmptyBodyHasASample()
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root);
        diagnostics.Start();
        var unknown = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("log"));
        unknown.Complete("transport_error", null, true);
        var empty = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("rum"));
        CountBody(empty.RequestBody, 0);
        CountBody(empty.ResponseBody, 0);
        empty.Complete("success", 204, false);
        var summary = diagnostics.Stop();

        Assert.Null(summary["counters"]!["log.upload_end.request_body_bytes"]);
        Assert.Null(summary["counters"]!["log.upload_end.response_body_bytes"]);
        Assert.Equal(1, Counter(summary, "log.upload_end.failure"));
        Assert.Equal(0, Counter(summary, "rum.upload_end.request_body_bytes"));
        Assert.Equal(1, Counter(summary, "rum.upload_end.request_body_bytes.samples"));
        Assert.Equal(0, Counter(summary, "rum.upload_end.response_body_bytes"));
        Assert.Equal(1, Counter(summary, "rum.upload_end.response_body_bytes.samples"));
    }

    [Fact]
    public void PartialFailureRetainsObservedBytesAndStatusWithoutClaimingTransferSuccess()
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root);
        var id = diagnostics.Start();
        var attempt = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("rum"));
        CountBody(attempt.RequestBody, 88);
        attempt.ObserveHttpStatus(200);
        attempt.ResponseBody.BeginSerialization();
        attempt.ResponseBody.Add(31);
        attempt.Complete("transport_error", null, true);
        var summary = diagnostics.Stop();
        var end = Assert.Single(diagnostics.Records(id), row => row["event_type"]!.GetValue<string>() == "upload_end");

        Assert.Equal("transport_error", end["outcome"]!.GetValue<string>());
        Assert.Equal(200, Number(end["http_status"]));
        Assert.Equal("application_stream", end["byte_source"]!.GetValue<string>());
        Assert.Equal("observed", end["byte_availability"]!["request"]!.GetValue<string>());
        Assert.Equal("partial", end["byte_availability"]!["response"]!.GetValue<string>());
        Assert.False(end["response_body_complete"]!.GetValue<bool>());
        Assert.Equal(31, Counter(summary, "rum.upload_end.response_body_bytes"));
        Assert.Equal(1, Counter(summary, "rum.upload_end.failure"));
        Assert.Null(summary["counters"]!["rum.upload_end.success"]);
        Assert.Null(summary["peak_bytes_per_second"]);
        Assert.Null(summary["process_network_bytes"]);
    }

    [Fact]
    public void DetailCapKeepsAggregatingAndRetainsBoundedFilesAndQueue()
    {
        using var files = new DiagnosticFiles();
        const long sessionBytes = 160 * 1024;
        const int attempts = 3000;
        const int queueCapacity = 4;
        using var diagnostics = new WindowsDiagnostics(files.Root, new DiagnosticsOptions
        {
            SessionBytes = sessionBytes,
            TotalBytes = sessionBytes * 2,
            QueueCapacity = queueCapacity
        });
        var id = diagnostics.Start();
        for (var i = 0; i < attempts; i++)
        {
            var attempt = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("replay"));
            CountBody(attempt.RequestBody, 11);
            attempt.Complete("success", 200, false);
            if (i % 100 == 0)
                Assert.InRange(Number(diagnostics.Status()["pending_records"]), 0, queueCapacity);
        }
        var summary = diagnostics.Stop();

        Assert.Equal(attempts, Counter(summary, "replay.upload_end.observations"));
        Assert.Equal(attempts * 11, Counter(summary, "replay.upload_end.request_body_bytes"));
        Assert.True(Number(summary["omitted_records"]) > 0);
        Assert.True(summary["incomplete"]!.GetValue<bool>());
        Assert.Equal(0, Number(summary["pending_records"]));
        Assert.Equal(attempts * 2, Number(summary["records"]) + Number(summary["omitted_records"]));
        var bytes = Directory.EnumerateFiles(Path.Combine(files.Root, id), "*", SearchOption.AllDirectories)
            .Sum(path => new FileInfo(path).Length);
        Assert.InRange(bytes, 1, sessionBytes);
    }

    [Fact]
    public void FailedCheckpointIsVisibleAndCannotThrowThroughTrafficCompletion()
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root);
        var id = diagnostics.Start();
        using var blocked = new FileStream(Path.Combine(files.Root, id, "summary.json"),
            FileMode.Open, FileAccess.Read, FileShare.None);
        var attempt = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("rum"));
        CountBody(attempt.RequestBody, 73);
        attempt.Complete("success", 200, false);
        var summary = diagnostics.Stop();

        Assert.Equal(73, Counter(summary, "rum.upload_end.request_body_bytes"));
        Assert.True(summary["incomplete"]!.GetValue<bool>());
        Assert.NotNull(summary["last_error"]);
        Assert.Null(SdkTrafficBridge.BeginAttempt("rum"));
    }

    [Fact]
    public void FailedDetailWriteStopsAppendingAndStillAggregatesLaterTraffic()
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root);
        var id = diagnostics.Start();
        using (var blocked = new FileStream(Path.Combine(files.Root, id, "events.jsonl"),
                   FileMode.Open, FileAccess.Read, FileShare.None))
        {
            var first = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("rum"));
            CountBody(first.RequestBody, 29);
            first.Complete("success", 200, false);
            Assert.True(SpinWait.SpinUntil(() => diagnostics.Status()["last_error"] is not null, TimeSpan.FromSeconds(5)));
        }
        var later = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("rum"));
        CountBody(later.RequestBody, 71);
        later.Complete("success", 200, false);
        var summary = diagnostics.Stop();

        Assert.Equal(100, Counter(summary, "rum.upload_end.request_body_bytes"));
        Assert.Equal(2, Counter(summary, "rum.upload_end.observations"));
        Assert.Equal(0, Number(summary["records"]));
        Assert.Equal(4, Number(summary["omitted_records"]));
        Assert.True(summary["incomplete"]!.GetValue<bool>());
        Assert.Equal("detail_write_failed", summary["last_error"]!.GetValue<string>());
        Assert.Empty(diagnostics.Records(id));
    }

    [Fact]
    public void AttemptCrossingPhaseBoundaryIsAttributedToItsCompletionPhase()
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root);
        var id = diagnostics.Start();
        diagnostics.SetPhase(DiagnosticsPhase.Warmup);
        diagnostics.SetPhase(DiagnosticsPhase.Measured);
        var attempt = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("rum"));
        CountBody(attempt.RequestBody, 144);
        diagnostics.SetPhase(DiagnosticsPhase.Drain);
        attempt.Complete("success", 200, false);
        diagnostics.SetPhase(DiagnosticsPhase.Finalize);
        var summary = diagnostics.Stop();

        var measured = summary["phases"]!["measured"]!;
        var drain = summary["phases"]!["drain"]!;
        Assert.Equal(1, Number(measured["counters"]!["rum.upload_start.observations"]));
        Assert.Null(measured["counters"]!["rum.upload_end.request_body_bytes"]);
        Assert.Equal(144, Number(drain["counters"]!["rum.upload_end.request_body_bytes"]));
        Assert.Equal(144, Number(drain["counters"]!["rum.upload_end.request_body_bytes.max"]));
        Assert.True(Number(measured["duration_ms"]) >= 0);
        Assert.True(Number(drain["duration_ms"]) >= 0);
        Assert.Equal("attempt_completion", summary["phase_attribution"]!.GetValue<string>());
        var record = Assert.Single(diagnostics.Records(id, 1, 1));
        Assert.Equal("upload_end", record["event_type"]!.GetValue<string>());
        Assert.Equal("measured", record["started_phase"]!.GetValue<string>());
        Assert.Equal("drain", record["phase"]!.GetValue<string>());
        Assert.Empty(diagnostics.Records(id, 2, 1));
    }

    [Fact]
    public void SummaryAndRecordResultsDoNotExposeMutableCollectorState()
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root);
        var id = diagnostics.Start();
        var attempt = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("rum"));
        CountBody(attempt.RequestBody, 42);
        attempt.Complete("success", 200, false);
        var status = diagnostics.Status();
        status["counters"]!["rum.upload_end.request_body_bytes"] = 99999;
        var summary = diagnostics.Stop();
        summary["state"] = "tampered";
        var records = diagnostics.Records(id);
        records[0]["session_id"] = "tampered";

        Assert.Equal(42, Counter(diagnostics.Summary(id), "rum.upload_end.request_body_bytes"));
        Assert.Equal("stopped", diagnostics.Summary(id)["state"]!.GetValue<string>());
        Assert.Equal(id, diagnostics.Records(id)[0]["session_id"]!.GetValue<string>());
    }

    private static void CountBody(SdkTrafficBodyCounter body, long bytes)
    {
        body.BeginSerialization();
        body.Add(bytes);
        body.EndSerialization();
    }

    private static double Counter(JsonObject summary, string key) => Number(summary["counters"]![key]);
    private static double Number(JsonNode? node) => double.Parse(Assert.IsAssignableFrom<JsonNode>(node).ToJsonString(), CultureInfo.InvariantCulture);
}
