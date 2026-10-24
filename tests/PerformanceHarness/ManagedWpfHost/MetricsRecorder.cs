using System.Collections.Concurrent;
using System.Diagnostics;
using System.Globalization;
using System.Text;
using System.Text.Json;

namespace Guance.Windows.Performance.ManagedWpfHost;

internal sealed class LatencyRecorder
{
    private readonly ConcurrentQueue<LatencySample> samples = new();
    private readonly Stopwatch processClock;

    public LatencyRecorder(Stopwatch processClock)
    {
        this.processClock = processClock;
    }

    public void Measure(string operation, string phase, Action action)
    {
        var started = Stopwatch.GetTimestamp();
        action();
        Record(operation, phase, Stopwatch.GetElapsedTime(started));
    }

    public T Measure<T>(string operation, string phase, Func<T> action)
    {
        var started = Stopwatch.GetTimestamp();
        var result = action();
        Record(operation, phase, Stopwatch.GetElapsedTime(started));
        return result;
    }

    public void Record(string operation, string phase, TimeSpan duration) =>
        samples.Enqueue(new LatencySample(
            processClock.Elapsed.TotalSeconds,
            phase,
            operation,
            duration.TotalMicroseconds));

    public IReadOnlyDictionary<string, LatencyStatistics> Summarize() => samples
        .GroupBy(item => $"{item.Phase}/{item.Operation}", StringComparer.Ordinal)
        .OrderBy(group => group.Key, StringComparer.Ordinal)
        .ToDictionary(
            group => group.Key,
            group => LatencyStatistics.From(group.Select(item => item.Microseconds)),
            StringComparer.Ordinal);

    public void WriteRaw(string outputDirectory)
    {
        using var writer = new StreamWriter(
            Path.Combine(outputDirectory, "api-and-ui-latency.csv"),
            append: false,
            new UTF8Encoding(false));
        writer.WriteLine("elapsed_seconds,phase,operation,microseconds");
        foreach (var sample in samples)
        {
            writer.WriteLine(string.Join(",",
                sample.ElapsedSeconds.ToString("F6", CultureInfo.InvariantCulture),
                Csv(sample.Phase),
                Csv(sample.Operation),
                sample.Microseconds.ToString("F3", CultureInfo.InvariantCulture)));
        }
    }

    private static string Csv(string value) => '"' + value.Replace("\"", "\"\"") + '"';
}

internal sealed record LatencySample(double ElapsedSeconds, string Phase, string Operation, double Microseconds);

internal sealed record LatencyStatistics(long Count, double P50, double P95, double P99, double P999, double Maximum)
{
    public static LatencyStatistics From(IEnumerable<double> values)
    {
        var sorted = values.Order().ToArray();
        if (sorted.Length == 0)
        {
            return new LatencyStatistics(0, 0, 0, 0, 0, 0);
        }

        return new LatencyStatistics(
            sorted.LongLength,
            Percentile(sorted, 0.50),
            Percentile(sorted, 0.95),
            Percentile(sorted, 0.99),
            Percentile(sorted, 0.999),
            sorted[^1]);
    }

    private static double Percentile(double[] sorted, double percentile)
    {
        var index = Math.Clamp((int)Math.Ceiling(percentile * sorted.Length) - 1, 0, sorted.Length - 1);
        return sorted[index];
    }
}

internal sealed class MetricsRecorder : IAsyncDisposable
{
    private readonly ITelemetryAdapter adapter;
    private readonly Stopwatch processClock;
    private readonly ConcurrentQueue<ProcessMetric> samples = new();
    private readonly CancellationTokenSource cancellation = new();
    private Task? samplingTask;
    private string phase = "startup";

    public MetricsRecorder(ITelemetryAdapter adapter, Stopwatch processClock)
    {
        this.adapter = adapter;
        this.processClock = processClock;
    }

    public void SetPhase(string value) => Volatile.Write(ref phase, value);

    public void Start()
    {
        samplingTask ??= Task.Run(() => SampleLoopAsync(cancellation.Token));
    }

    public async ValueTask DisposeAsync()
    {
        cancellation.Cancel();
        if (samplingTask is not null)
        {
            try
            {
                await samplingTask.ConfigureAwait(false);
            }
            catch (OperationCanceledException)
            {
            }
        }

        cancellation.Dispose();
    }

    public void WriteRaw(string outputDirectory)
    {
        using var writer = new StreamWriter(
            Path.Combine(outputDirectory, "process-timeseries.csv"),
            append: false,
            new UTF8Encoding(false));
        writer.WriteLine(
            "elapsed_seconds,phase,cpu_one_core_percent,cpu_machine_percent,private_bytes,working_set_bytes,total_allocated_bytes,gen0_count,gen1_count,gen2_count,thread_count,handle_count,rum_enqueued,rum_dropped,rum_upload_success,rum_upload_retry,rum_upload_terminal_failure,replay_upload_success,replay_upload_retry,replay_upload_terminal_failure,logs_enqueued,logs_dropped,log_upload_success,log_upload_retry,log_upload_terminal_failure,cache_allocated_bytes,cache_file_count,token_leak_count");
        foreach (var item in samples)
        {
            writer.WriteLine(item.ToCsv());
        }
    }

    public ProcessMetric? Last => samples.LastOrDefault();

    private async Task SampleLoopAsync(CancellationToken cancellationToken)
    {
        using var process = Process.GetCurrentProcess();
        var previousCpu = process.TotalProcessorTime;
        var previousWall = processClock.Elapsed;
        using var timer = new PeriodicTimer(TimeSpan.FromSeconds(1));
        while (await timer.WaitForNextTickAsync(cancellationToken).ConfigureAwait(false))
        {
            process.Refresh();
            var nowWall = processClock.Elapsed;
            var nowCpu = process.TotalProcessorTime;
            var wallDelta = nowWall - previousWall;
            var cpuDelta = nowCpu - previousCpu;
            previousWall = nowWall;
            previousCpu = nowCpu;
            var oneCorePercent = wallDelta.TotalMilliseconds <= 0
                ? 0
                : cpuDelta.TotalMilliseconds / wallDelta.TotalMilliseconds * 100;

            TelemetrySnapshot telemetry;
            try
            {
                telemetry = adapter.Snapshot();
            }
            catch
            {
                telemetry = TelemetrySnapshot.Empty;
            }

            samples.Enqueue(new ProcessMetric(
                nowWall.TotalSeconds,
                Volatile.Read(ref phase),
                oneCorePercent,
                oneCorePercent / Environment.ProcessorCount,
                process.PrivateMemorySize64,
                process.WorkingSet64,
                GC.GetTotalAllocatedBytes(precise: false),
                GC.CollectionCount(0),
                GC.CollectionCount(1),
                GC.CollectionCount(2),
                SafeCount(() => process.Threads.Count),
                SafeCount(() => process.HandleCount),
                telemetry));
        }
    }

    private static int SafeCount(Func<int> value)
    {
        try
        {
            return value();
        }
        catch
        {
            return -1;
        }
    }
}

internal sealed record ProcessMetric(
    double ElapsedSeconds,
    string Phase,
    double CpuOneCorePercent,
    double CpuMachinePercent,
    long PrivateBytes,
    long WorkingSetBytes,
    long TotalAllocatedBytes,
    int Gen0Count,
    int Gen1Count,
    int Gen2Count,
    int ThreadCount,
    int HandleCount,
    TelemetrySnapshot Telemetry)
{
    public string ToCsv() => string.Join(",",
        ElapsedSeconds.ToString("F6", CultureInfo.InvariantCulture),
        Csv(Phase),
        CpuOneCorePercent.ToString("F3", CultureInfo.InvariantCulture),
        CpuMachinePercent.ToString("F3", CultureInfo.InvariantCulture),
        PrivateBytes,
        WorkingSetBytes,
        TotalAllocatedBytes,
        Gen0Count,
        Gen1Count,
        Gen2Count,
        ThreadCount,
        HandleCount,
        Telemetry.RumEnqueued,
        Telemetry.RumDropped,
        Telemetry.RumUploadSuccess,
        Telemetry.RumUploadRetry,
        Telemetry.RumUploadTerminalFailure,
        Telemetry.ReplayUploadSuccess,
        Telemetry.ReplayUploadRetry,
        Telemetry.ReplayUploadTerminalFailure,
        Telemetry.LogsEnqueued,
        Telemetry.LogsDropped,
        Telemetry.LogUploadSuccess,
        Telemetry.LogUploadRetry,
        Telemetry.LogUploadTerminalFailure,
        Telemetry.CacheAllocatedBytes,
        Telemetry.CacheFileCount,
        Telemetry.TokenLeakCount);

    private static string Csv(string value) => '"' + value.Replace("\"", "\"\"") + '"';
}

internal sealed record GeneratedCounters(long Actions, long Logs, long Resources, long Errors, long LongTasks, long UiMutations)
{
    public static GeneratedCounters operator +(GeneratedCounters left, GeneratedCounters right) => new(
        left.Actions + right.Actions,
        left.Logs + right.Logs,
        left.Resources + right.Resources,
        left.Errors + right.Errors,
        left.LongTasks + right.LongTasks,
        left.UiMutations + right.UiMutations);

    public static GeneratedCounters Empty { get; } = new(0, 0, 0, 0, 0, 0);
}

internal sealed record RunSummary(
    string RunId,
    string Mode,
    string Profile,
    string Calibration,
    string Architecture,
    DateTimeOffset StartedAt,
    DateTimeOffset CompletedAt,
    double DurationScale,
    double StartupToFirstFrameMilliseconds,
    bool Headless,
    bool WebViewEnabled,
    bool WebViewReady,
    int TokenLeakCount,
    GeneratedCounters Generated,
    TelemetrySnapshot FinalTelemetry,
    ProcessMetric? FinalProcessMetric,
    IReadOnlyDictionary<string, LatencyStatistics> Latencies,
    string? Failure)
{
    public void Write(string outputDirectory)
    {
        File.WriteAllText(
            Path.Combine(outputDirectory, "summary.json"),
            JsonSerializer.Serialize(this, new JsonSerializerOptions { WriteIndented = true }),
            new UTF8Encoding(false));
    }
}
