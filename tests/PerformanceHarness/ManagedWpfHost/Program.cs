using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
using System.Windows;

namespace Guance.Windows.Performance.ManagedWpfHost;

internal static class Program
{
    [STAThread]
    public static int Main(string[] args)
    {
        var processClock = Stopwatch.StartNew();
        HarnessOptions? options = null;
        try
        {
            options = HarnessOptions.Parse(args);
            Directory.CreateDirectory(options.OutputDirectory);
            return RunApplication(options, processClock);
        }
        catch (Exception ex)
        {
            if (options is not null)
            {
                File.WriteAllText(
                    Path.Combine(options.OutputDirectory, "startup-failure.txt"),
                    ex.ToString(),
                    new UTF8Encoding(false));
            }
            return 2;
        }
    }

    private static int RunApplication(HarnessOptions options, Stopwatch processClock)
    {
        var startedAt = DateTimeOffset.UtcNow;
        var token = Environment.GetEnvironmentVariable("GUANCE_PERF_CLIENT_TOKEN") ?? string.Empty;
        using var leakGuard = new TokenLeakGuard(token, options.OutputDirectory);
        using var selfTraffic = new SelfTrafficSession(options.OutputDirectory);
        var profile = LoadProfile.Load(options.ProfilePath);
        var latency = new LatencyRecorder(processClock);
        // WPF automatic instrumentation attaches to Application.Current during SDK setup.
        var app = new Application { ShutdownMode = ShutdownMode.OnExplicitShutdown };
        var adapter = TelemetryAdapterFactory.Create(options, leakGuard);
        var metrics = new MetricsRecorder(adapter, processClock);
        var window = new PerformanceWindow(options, profile, adapter, latency, metrics);
        var firstFrameMilliseconds = 0d;
        var exitCode = 0;
        var started = 0;
        string? failure = null;

        app.DispatcherUnhandledException += (_, eventArgs) =>
        {
            failure ??= leakGuard.Redact(eventArgs.Exception.ToString());
            exitCode = 3;
            eventArgs.Handled = true;
            app.Shutdown(exitCode);
        };

        window.ContentRendered += async (_, _) =>
        {
            if (Interlocked.Exchange(ref started, 1) != 0)
            {
                return;
            }

            firstFrameMilliseconds = processClock.Elapsed.TotalMilliseconds;
            latency.Record("startup_to_first_frame", "startup", processClock.Elapsed);
            File.WriteAllText(
                Path.Combine(options.OutputDirectory, "ready.json"),
                JsonSerializer.Serialize(new
                {
                    timestamp = DateTimeOffset.UtcNow,
                    mode = adapter.Mode,
                    processId = Environment.ProcessId,
                    startupToFirstFrameMilliseconds = firstFrameMilliseconds
                }, new JsonSerializerOptions { WriteIndented = true }),
                new UTF8Encoding(false));

            using var cancellation = new CancellationTokenSource();
            TelemetrySnapshot finalTelemetry = TelemetrySnapshot.Empty;
            try
            {
                await window.RunAsync(cancellation.Token);
                finalTelemetry = adapter.Snapshot();
            }
            catch (Exception ex)
            {
                failure = leakGuard.Redact(ex.ToString());
                exitCode = 4;
            }
            finally
            {
                try
                {
                    await window.DisposeAsync();
                    await metrics.DisposeAsync();
                    await adapter.DisposeAsync();
                    selfTraffic.StopAndExport();
                }
                catch (Exception ex)
                {
                    failure ??= leakGuard.Redact(ex.ToString());
                    exitCode = 5;
                }

                latency.WriteRaw(options.OutputDirectory);
                metrics.WriteRaw(options.OutputDirectory);
                var summary = new RunSummary(
                    options.RunId,
                    adapter.Mode,
                    profile.Name,
                    profile.Calibration,
                    RuntimeInformation.ProcessArchitecture.ToString(),
                    startedAt,
                    DateTimeOffset.UtcNow,
                    options.DurationScale,
                    firstFrameMilliseconds,
                    options.Headless,
                    !options.SkipWebView,
                    window.WebViewReady,
                    leakGuard.LeakCount,
                    window.Generated,
                    finalTelemetry,
                    metrics.Last,
                    latency.Summarize(),
                    failure);
                summary.Write(options.OutputDirectory);
                app.Shutdown(exitCode);
            }
        };

        window.Show();
        app.Run();
        return exitCode;
    }
}
