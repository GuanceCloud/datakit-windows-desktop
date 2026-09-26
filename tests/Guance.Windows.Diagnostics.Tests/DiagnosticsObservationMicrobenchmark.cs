using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Text.Json.Nodes;
using Guance.Windows.Diagnostics;
using Xunit;
using Xunit.Abstractions;

namespace Guance.Windows.Diagnostics.Tests;

public sealed class DiagnosticsObservationMicrobenchmark(ITestOutputHelper output)
{
    [Fact]
    [Trait("Category", "Microbenchmark")]
    public void RecordDisabledAndEnabledObservationOverhead()
    {
        const int attempts = 10000;
        const int repetitions = 3;
        using var files = new DiagnosticFiles();
        var runs = new JsonArray();
        foreach (var enabled in new[] { false, true })
        {
            // Warm JIT and collector paths separately; warmup is not reported.
            _ = Measure(files.Root, enabled, 1000, -1);
            for (var repetition = 0; repetition < repetitions; repetition++)
                runs.Add(Measure(files.Root, enabled, attempts, repetition));
        }

        var report = new JsonObject
        {
            ["scope"] = "managed_observation_bridge_microbenchmark",
            ["measured_at_utc"] = DateTimeOffset.UtcNow.ToString("O"),
            ["os"] = RuntimeInformation.OSDescription,
            ["runtime"] = RuntimeInformation.FrameworkDescription,
            ["processor_count"] = Environment.ProcessorCount,
#if DEBUG
            ["build_configuration"] = "Debug",
#else
            ["build_configuration"] = "Release",
#endif
            ["attempts_per_run"] = attempts,
            ["repetitions"] = repetitions,
            ["notes"] = "Synthetic bridge calls with a real local collector; no HTTP transport or SDK event workload. " +
                "CPU and allocations are process-wide; working-set deltas include runtime/writer effects. " +
                "Enabled collection uses default bounded queue and may omit details while preserving aggregates. " +
                "Observation interval excludes Stop; separate drain time and final storage are reported. " +
                "No SLA threshold is asserted; this is not application performance acceptance.",
            ["runs"] = runs
        };
        var directory = FindRepositoryRoot();
        var reportPath = Path.Combine(directory, "docs", "windows-self-traffic-managed-microbenchmark.json");
        Directory.CreateDirectory(Path.GetDirectoryName(reportPath)!);
        var json = report.ToJsonString(new JsonSerializerOptions { WriteIndented = true });
        File.WriteAllText(reportPath, json);
        output.WriteLine(json);
        output.WriteLine("Local report: " + reportPath);
    }

    private static JsonObject Measure(string root, bool enabled, int attempts, int repetition)
    {
        using var diagnostics = enabled ? new WindowsDiagnostics(root) : null;
        var session = diagnostics?.Start();
        using var process = Process.GetCurrentProcess();
        process.Refresh();
        var workingSet = process.WorkingSet64;
        var cpu = process.TotalProcessorTime;
        var allocated = GC.GetTotalAllocatedBytes(precise: true);
        var timer = Stopwatch.StartNew();
        for (var i = 0; i < attempts; i++)
        {
            var attempt = SdkTrafficBridge.BeginAttempt("rum");
            if (attempt is null) continue;
            attempt.RequestBody.BeginSerialization();
            attempt.RequestBody.Add(1024);
            attempt.RequestBody.EndSerialization();
            attempt.ResponseBody.BeginSerialization();
            attempt.ResponseBody.Add(32);
            attempt.ResponseBody.EndSerialization();
            attempt.Complete("success", 200, false);
        }
        timer.Stop();
        process.Refresh();
        var observationCpu = (process.TotalProcessorTime - cpu).TotalMilliseconds;
        var observationAllocated = GC.GetTotalAllocatedBytes(precise: true) - allocated;
        var observationWorkingSet = process.WorkingSet64 - workingSet;
        var drain = Stopwatch.StartNew();
        var summary = diagnostics?.Stop();
        drain.Stop();
        var diskBytes = session is null ? 0 : Directory.EnumerateFiles(Path.Combine(root, session))
            .Sum(path => new FileInfo(path).Length);
        if (summary is not null)
            Assert.Equal(attempts, summary["counters"]!["rum.upload_end.observations"]!.GetValue<double>());
        else
            Assert.Null(SdkTrafficBridge.BeginAttempt("rum"));
        var row = new JsonObject
        {
            ["enabled"] = enabled,
            ["repetition"] = repetition,
            ["observation_wall_ms"] = timer.Elapsed.TotalMilliseconds,
            ["observation_process_cpu_ms"] = observationCpu,
            ["observation_allocated_bytes_process"] = observationAllocated,
            ["observation_working_set_delta_bytes"] = observationWorkingSet,
            ["diagnostic_drain_wall_ms"] = enabled ? drain.Elapsed.TotalMilliseconds : 0,
            ["diagnostic_disk_bytes"] = diskBytes,
            ["records"] = summary?["records"]?.DeepClone() ?? JsonValue.Create(0),
            ["omitted_records"] = summary?["omitted_records"]?.DeepClone() ?? JsonValue.Create(0)
        };
        if (session is not null) diagnostics!.DeleteSession(session);
        return row;
    }

    private static string FindRepositoryRoot()
    {
        for (var candidate = new DirectoryInfo(AppContext.BaseDirectory); candidate is not null; candidate = candidate.Parent)
            if (File.Exists(Path.Combine(candidate.FullName, "Directory.Build.props")) &&
                Directory.Exists(Path.Combine(candidate.FullName, "src", "Guance.Windows")))
                return candidate.FullName;
        throw new DirectoryNotFoundException("Cannot find the repository for the local benchmark report.");
    }
}
