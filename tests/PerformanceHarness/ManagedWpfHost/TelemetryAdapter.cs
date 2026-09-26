#if GUANCE_SDK
using Guance.Windows;
#endif
using System.Net.Http;

namespace Guance.Windows.Performance.ManagedWpfHost;

internal interface ITelemetryAdapter : IAsyncDisposable
{
    string Mode { get; }
    HttpMessageHandler CreateHttpMessageHandler();
    void AttachWebView(object webView);
    void DetachWebView(object webView);
    void AddAction(int sequence, IReadOnlyDictionary<string, object?> properties);
    void AddLog(int sequence, IReadOnlyDictionary<string, object?> properties);
    void AddResource(int sequence, IReadOnlyDictionary<string, object?> properties);
    void AddError(int sequence, IReadOnlyDictionary<string, object?> properties);
    void AddLongTask(int sequence, IReadOnlyDictionary<string, object?> properties);
    TelemetrySnapshot Snapshot();
    Task FlushAsync(CancellationToken cancellationToken);
}

internal static class TelemetryAdapterFactory
{
    public static ITelemetryAdapter Create(HarnessOptions options, TokenLeakGuard leakGuard)
    {
#if GUANCE_SDK
        return new GuanceTelemetryAdapter(options, leakGuard);
#else
        return new DisabledTelemetryAdapter();
#endif
    }
}

internal sealed class DisabledTelemetryAdapter : ITelemetryAdapter
{
    public string Mode => "disabled";
    public HttpMessageHandler CreateHttpMessageHandler() => new HttpClientHandler();
    public void AttachWebView(object webView) { }
    public void DetachWebView(object webView) { }
    public void AddAction(int sequence, IReadOnlyDictionary<string, object?> properties) { }
    public void AddLog(int sequence, IReadOnlyDictionary<string, object?> properties) { }
    public void AddResource(int sequence, IReadOnlyDictionary<string, object?> properties) { }
    public void AddError(int sequence, IReadOnlyDictionary<string, object?> properties) { }
    public void AddLongTask(int sequence, IReadOnlyDictionary<string, object?> properties) { }
    public TelemetrySnapshot Snapshot() => TelemetrySnapshot.Empty;
    public Task FlushAsync(CancellationToken cancellationToken) => Task.CompletedTask;
    public ValueTask DisposeAsync() => ValueTask.CompletedTask;
}

#if GUANCE_SDK
internal sealed class GuanceTelemetryAdapter : ITelemetryAdapter
{
    private readonly TokenLeakGuard leakGuard;
    private readonly string runId;
    private int disposed;
    private int telemetryStopped;

    public GuanceTelemetryAdapter(HarnessOptions options, TokenLeakGuard leakGuard)
    {
        this.leakGuard = leakGuard;
        runId = options.RunId;
        var token = Environment.GetEnvironmentVariable("GUANCE_PERF_CLIENT_TOKEN");
        if (string.IsNullOrWhiteSpace(token))
        {
            throw new InvalidOperationException("GUANCE_PERF_CLIENT_TOKEN must be set for SDK-enabled runs.");
        }

        var cacheDirectory = Path.Combine(options.OutputDirectory, "sdk-cache");
        Directory.CreateDirectory(cacheDirectory);
        var config = new GuanceConfig
        {
            DatawayUrl = options.IntakeUrl.AbsoluteUri.TrimEnd('/'),
            ClientToken = token,
            RumAppId = options.RumAppId,
            ServiceName = options.ServiceName,
            Env = options.DeploymentEnvironment,
            Version = options.ApplicationVersion,
            HttpTimeout = options.HttpTimeout,
            SessionSamplingRate = 100,
            SessionOnErrorSamplingRate = 100,
            CacheDirectory = cacheDirectory,
            Cache = new CacheOptions
            {
                MaxDiskBytes = options.CacheMaxBytes,
                MaxFiles = 1_024,
                MaxBatchItems = 50,
                MaxBatchBytes = 512L * 1024
            },
            Upload = new UploadOptions
            {
                MaxBytesPerSecond = 256L * 1024,
                BurstBytes = 2L * 1024 * 1024,
                MaxRequestsPerSecond = 2,
                MaxConcurrentRequests = 1,
                MaxBatchesPerCycle = 4
            },
            Logging = new LogConfig
            {
                EnableCustomLog = true,
                EnableLinkRumData = true,
                SamplingRate = 100,
                GlobalContext = new Dictionary<string, object?>
                {
                    ["test_run_id"] = options.RunId,
                    ["workload_calibration"] = "unscaled_synthetic"
                }
            },
            Trace = new TraceConfig
            {
                EnableAutoTrace = true,
                EnableLinkRumData = true,
                SamplingRate = 100,
                TraceType = TraceType.TraceParent,
                ShouldTrace = uri => string.Equals(uri.Host, options.WorkloadUrl.Host, StringComparison.OrdinalIgnoreCase)
            },
            SessionReplay = new RumSessionReplayConfig
            {
                Enabled = true,
                SamplingRate = 100,
                OnErrorSamplingRate = 100,
                TextAndInputPrivacy = SessionReplayTextAndInputPrivacy.MaskAll,
                TouchPrivacy = SessionReplayTouchPrivacy.Show,
                ImagePrivacy = SessionReplayImagePrivacy.MaskAll,
                FlushInterval = TimeSpan.FromSeconds(5)
            },
            DiagnosticListener = item => leakGuard.Record(
                item.Timestamp,
                item.Level.ToString(),
                item.Source,
                item.Message,
                item.Exception)
        };

        GuanceSdk.Init(config);
        GuanceSdk.AddGlobalContext("test_run_id", options.RunId);
        GuanceSdk.AddRumGlobalContext("test_run_id", options.RunId);
        GuanceSdk.EnableAutomaticInstrumentation(new AutomaticInstrumentationOptions
        {
            EnableWpf = true,
            EnableWinForms = false,
            EnableWinUI = false,
            EnableWebView = true,
            EnableHttpClient = true,
            EnableUnhandledException = true,
            EnableUiThreadBlock = true,
            EnableAppLaunch = true,
            UiThreadBlockThreshold = TimeSpan.FromMilliseconds(200),
            UiThreadProbeInterval = TimeSpan.FromMilliseconds(100),
            UiThreadLongTaskCooldown = TimeSpan.FromSeconds(2)
        });
        GuanceSdk.StartView("PerformanceHarness", CommonProperties(options.RunId));
        GuanceSdk.StartSessionReplayRecording();
    }

#if STABLE_SDK
    public string Mode => "stable";
#else
    public string Mode => "candidate";
#endif

    public HttpMessageHandler CreateHttpMessageHandler() => GuanceSdk.CreateHttpMessageHandler();
    public void AttachWebView(object webView) => GuanceSdk.AttachWebView(webView);
    public void DetachWebView(object webView) => GuanceSdk.DetachWebView(webView);

    public void AddAction(int sequence, IReadOnlyDictionary<string, object?> properties) =>
        GuanceSdk.AddAction($"Synthetic action {sequence % 32}", "performance", TimeSpan.FromMilliseconds(2), properties);

    public void AddLog(int sequence, IReadOnlyDictionary<string, object?> properties) =>
        GuanceSdk.AddLog($"Synthetic performance log {sequence}", LogStatus.Info, properties);

    public void AddResource(int sequence, IReadOnlyDictionary<string, object?> properties)
    {
        var resourceId = GuanceSdk.StartResource($"https://synthetic.invalid/resource/{sequence}", "GET", properties);
        GuanceSdk.StopResource(resourceId, 200, responseSize: 4096, requestSize: 128, resourceType: "fetch", properties: properties);
    }

    public void AddError(int sequence, IReadOnlyDictionary<string, object?> properties) =>
        GuanceSdk.AddError(
            "synthetic stack",
            $"Synthetic performance error {sequence}",
            "SyntheticPerformanceError",
            "performance_harness",
            properties);

    public void AddLongTask(int sequence, IReadOnlyDictionary<string, object?> properties) =>
        GuanceSdk.AddLongTask(TimeSpan.FromMilliseconds(75 + sequence % 25), "synthetic stack", properties);

    public TelemetrySnapshot Snapshot()
    {
        var rum = GuanceSdk.GetDiagnosticsSnapshot();
        var cache = GuanceSdk.GetCacheDiagnosticsSnapshot();
        var logs = GuanceSdk.GetLogDiagnosticsSnapshot();
        return new TelemetrySnapshot(
            rum.RumEventsEnqueued,
            rum.RumEventsDroppedBySampling,
            rum.RumUploadSuccessCount,
            rum.RumUploadRetryCount,
            rum.RumUploadTerminalFailureCount,
            rum.ReplayUploadSuccessCount,
            rum.ReplayUploadRetryCount,
            rum.ReplayUploadTerminalFailureCount,
            logs.LogsEnqueued,
            logs.LogsDroppedByConfiguration + logs.LogsDroppedBySampling + logs.LogsDroppedByLevel + logs.LogsDroppedByCapacity,
            logs.UploadSuccessCount,
            logs.UploadRetryCount,
            logs.UploadTerminalFailureCount,
            cache.AllocatedBytes,
            cache.FileCount,
            leakGuard.LeakCount);
    }

    public async Task FlushAsync(CancellationToken cancellationToken)
    {
        StopTelemetry();
        while (true)
        {
            await GuanceSdk.FlushAsync(cancellationToken).ConfigureAwait(false);
            var snapshot = Snapshot();
            if (snapshot.CacheAllocatedBytes == 0 && snapshot.CacheFileCount == 0)
            {
                return;
            }
            await Task.Delay(TimeSpan.FromMilliseconds(100), cancellationToken).ConfigureAwait(false);
        }
    }

    public async ValueTask DisposeAsync()
    {
        if (Interlocked.Exchange(ref disposed, 1) != 0)
        {
            return;
        }

        try
        {
            StopTelemetry();
            await GuanceSdk.ShutdownAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            leakGuard.Record(DateTimeOffset.UtcNow, "Error", "shutdown", ex.Message, ex);
        }
    }

    private void StopTelemetry()
    {
        if (Interlocked.Exchange(ref telemetryStopped, 1) != 0)
        {
            return;
        }
        GuanceSdk.StopSessionReplayRecording();
        GuanceSdk.StopView(CommonProperties(runId));
    }

    private static IReadOnlyDictionary<string, object?> CommonProperties(string value) =>
        new Dictionary<string, object?> { ["test_run_id"] = value };
}
#endif

internal sealed record TelemetrySnapshot(
    long RumEnqueued,
    long RumDropped,
    long RumUploadSuccess,
    long RumUploadRetry,
    long RumUploadTerminalFailure,
    long ReplayUploadSuccess,
    long ReplayUploadRetry,
    long ReplayUploadTerminalFailure,
    long LogsEnqueued,
    long LogsDropped,
    long LogUploadSuccess,
    long LogUploadRetry,
    long LogUploadTerminalFailure,
    long CacheAllocatedBytes,
    int CacheFileCount,
    int TokenLeakCount)
{
    public static TelemetrySnapshot Empty { get; } = new(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}
