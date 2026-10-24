using System.Collections.Concurrent;
using System.Diagnostics;
using System.Net.Http;
using System.Threading.Channels;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Media;
using System.Windows.Threading;
using Microsoft.Web.WebView2.Wpf;

namespace Guance.Windows.Performance.ManagedWpfHost;

internal sealed class PerformanceWindow : Window, IAsyncDisposable
{
    private readonly HarnessOptions options;
    private readonly LoadProfile profile;
    private readonly ITelemetryAdapter adapter;
    private readonly LatencyRecorder latency;
    private readonly MetricsRecorder metrics;
    private readonly HttpClient httpClient;
    private readonly HttpClient controlClient = new(new HttpClientHandler())
    {
        Timeout = TimeSpan.FromSeconds(5)
    };
    private readonly List<TextBlock> uiNodes = new();
    private readonly TextBlock status = new();
    private readonly WebView2? webView;
    private readonly Channel<SdkWorkItem> sdkWorkQueue;
    private readonly Task[] sdkWorkers;
    private readonly ConcurrentBag<Task> asynchronousWork = [];
    private int sequence;
    private int sdkWorkQueueCompleted;
    private bool webViewAttached;
    private bool webViewWorkloadStopped;

    public PerformanceWindow(
        HarnessOptions options,
        LoadProfile profile,
        ITelemetryAdapter adapter,
        LatencyRecorder latency,
        MetricsRecorder metrics)
    {
        this.options = options;
        this.profile = profile;
        this.adapter = adapter;
        this.latency = latency;
        this.metrics = metrics;
        httpClient = new HttpClient(adapter.CreateHttpMessageHandler())
        {
            Timeout = TimeSpan.FromSeconds(5)
        };
        sdkWorkQueue = Channel.CreateUnbounded<SdkWorkItem>(new UnboundedChannelOptions
        {
            AllowSynchronousContinuations = false,
            SingleReader = false,
            SingleWriter = false
        });
        var workerCount = int.TryParse(Environment.GetEnvironmentVariable("GUANCE_PERF_WORKERS"), out var requestedWorkers)
            ? Math.Clamp(requestedWorkers, 1, 8)
            : Math.Clamp(Environment.ProcessorCount / 2, 4, 8);
        sdkWorkers = Enumerable.Range(0, workerCount)
            .Select(_ => Task.Run(ConsumeSdkWorkAsync))
            .ToArray();

        Title = $"Guance Windows performance harness - {adapter.Mode}";
        Width = options.Headless ? 2 : 1280;
        Height = options.Headless ? 2 : 800;
        ShowInTaskbar = !options.Headless;
        WindowStartupLocation = options.Headless ? WindowStartupLocation.Manual : WindowStartupLocation.CenterScreen;
        if (options.Headless)
        {
            Left = -30_000;
            Top = -30_000;
            Opacity = 0.01;
            WindowStyle = WindowStyle.None;
        }

        var root = new Grid();
        root.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        root.RowDefinitions.Add(new RowDefinition { Height = new GridLength(1, GridUnitType.Star) });
        if (!options.SkipWebView)
        {
            root.RowDefinitions.Add(new RowDefinition { Height = new GridLength(240) });
        }

        status.Margin = new Thickness(8);
        status.FontFamily = new FontFamily("Consolas");
        status.Text = $"mode={adapter.Mode} profile={profile.Name} state=starting";
        root.Children.Add(status);

        var panel = new UniformGrid { Columns = 30 };
        for (var index = 0; index < profile.UiNodeCount; index++)
        {
            var node = new TextBlock
            {
                Text = $"Node {index:D4}",
                Margin = new Thickness(1),
                Padding = new Thickness(2),
                Background = index % 2 == 0 ? Brushes.AliceBlue : Brushes.WhiteSmoke
            };
            uiNodes.Add(node);
            panel.Children.Add(node);
        }

        var scroller = new ScrollViewer
        {
            Content = panel,
            HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled,
            VerticalScrollBarVisibility = ScrollBarVisibility.Auto
        };
        Grid.SetRow(scroller, 1);
        root.Children.Add(scroller);

        if (!options.SkipWebView)
        {
            webView = new WebView2();
            Grid.SetRow(webView, 2);
            root.Children.Add(webView);
        }

        Content = root;
    }

    public bool WebViewReady { get; private set; }
    public GeneratedCounters Generated { get; private set; } = GeneratedCounters.Empty;

    public async Task RunAsync(CancellationToken cancellationToken)
    {
        metrics.Start();
        if (webView is not null)
        {
            await InitializeWebViewAsync(cancellationToken).ConfigureAwait(true);
        }

        foreach (var phase in profile.Phases)
        {
            cancellationToken.ThrowIfCancellationRequested();
            if (string.Equals(phase.Name, "exit-and-cleanup", StringComparison.Ordinal))
            {
                await StopWebViewWorkloadAsync().ConfigureAwait(false);
            }
            metrics.SetPhase(phase.Name);
            if (!options.SkipIntakeControl)
            {
                await SetIntakeStatusAsync(phase.IntakeStatusCode, cancellationToken).ConfigureAwait(false);
            }
            await Dispatcher.InvokeAsync(
                () => status.Text = $"mode={adapter.Mode} profile={profile.Name} phase={phase.Name}",
                DispatcherPriority.Background,
                cancellationToken);
            var generated = await RunPhaseAsync(phase, cancellationToken).ConfigureAwait(false);
            Generated += generated;
        }

        metrics.SetPhase("drain-scheduled-work");
        SelfTrafficSession.MarkDrain();
        await DrainScheduledWorkAsync(cancellationToken).ConfigureAwait(false);
        metrics.SetPhase("flush");
        await StopWebViewWorkloadAsync().ConfigureAwait(false);
        if (options.SkipFinalFlush)
        {
            return;
        }
        using var flushCancellation = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        flushCancellation.CancelAfter(options.FlushTimeout);
        try
        {
            await adapter.FlushAsync(flushCancellation.Token).ConfigureAwait(false);
        }
        catch (OperationCanceledException) when (!cancellationToken.IsCancellationRequested)
        {
            throw new TimeoutException(
                $"SDK flush did not finish within {options.FlushTimeout.TotalSeconds:0} seconds after workload producers stopped.");
        }
    }

    public async ValueTask DisposeAsync()
    {
        CompleteSdkWorkQueue();
        try
        {
            await Task.WhenAll(sdkWorkers).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        }
        catch (TimeoutException)
        {
        }

        if (webView is not null)
        {
            if (webViewAttached)
            {
                adapter.DetachWebView(webView);
            }

            await Dispatcher.InvokeAsync(webView.Dispose);
        }

        httpClient.Dispose();
        controlClient.Dispose();
    }

    private async Task SetIntakeStatusAsync(int statusCode, CancellationToken cancellationToken)
    {
        using var response = await controlClient.PostAsync(
            new Uri(options.WorkloadUrl, $"/__control/status/{statusCode}"),
            content: null,
            cancellationToken).ConfigureAwait(false);
        response.EnsureSuccessStatusCode();
    }

    private async Task InitializeWebViewAsync(CancellationToken cancellationToken)
    {
        if (webView is null)
        {
            return;
        }

        try
        {
            adapter.AttachWebView(webView);
            webViewAttached = true;
            await webView.EnsureCoreWebView2Async().ConfigureAwait(true);
            webView.Source = new Uri(options.WorkloadUrl, "/workload.html");
            WebViewReady = true;
        }
        catch (Exception ex)
        {
            status.Text = $"WebView unavailable: {ex.GetType().Name}";
            WebViewReady = false;
        }

        cancellationToken.ThrowIfCancellationRequested();
    }

    private async Task StopWebViewWorkloadAsync()
    {
        if (webView is null || webViewWorkloadStopped)
        {
            return;
        }

        webViewWorkloadStopped = true;
        Task<string>? stopTimer = null;
        await Dispatcher.InvokeAsync(() =>
        {
            if (WebViewReady && webView.CoreWebView2 is not null)
            {
                stopTimer = webView.CoreWebView2.ExecuteScriptAsync(
                    "if (window.__guancePerformanceTimer) { clearInterval(window.__guancePerformanceTimer); window.__guancePerformanceTimer = null; }");
            }
        });
        if (stopTimer is not null)
        {
            await stopTimer.ConfigureAwait(false);
        }

        await Dispatcher.InvokeAsync(() =>
        {
            if (webViewAttached)
            {
                adapter.DetachWebView(webView);
                webViewAttached = false;
            }
            webView.Source = new Uri("about:blank");
        });
    }

    private async Task<GeneratedCounters> RunPhaseAsync(LoadPhase phase, CancellationToken cancellationToken)
    {
        var duration = TimeSpan.FromSeconds(Math.Max(0.1, phase.DurationSeconds * options.DurationScale));
        var producers = new[]
        {
            ProduceAtFixedRateAsync(phase.ActionsPerSecond, duration, current =>
            {
                var properties = CreateProperties(current);
                QueueSdkWork("add_action", phase.Name, () => adapter.AddAction(current, properties));
            }, cancellationToken),
            ProduceAtFixedRateAsync(phase.LogsPerSecond, duration, current =>
            {
                var properties = CreateProperties(current);
                QueueSdkWork("add_log", phase.Name, () => adapter.AddLog(current, properties));
            }, cancellationToken),
            ProduceAtFixedRateAsync(phase.ResourcesPerSecond, duration, current =>
            {
                if ((current & 1) == 0)
                {
                    var properties = CreateProperties(current);
                    QueueSdkWork("manual_resource", phase.Name, () => adapter.AddResource(current, properties));
                }
                else
                {
                    asynchronousWork.Add(SendResourceAsync(current, phase.Name, cancellationToken));
                }
            }, cancellationToken),
            ProduceAtFixedRateAsync(phase.ErrorsPerSecond, duration, current =>
            {
                var properties = CreateProperties(current);
                QueueSdkWork("add_error", phase.Name, () => adapter.AddError(current, properties));
            }, cancellationToken),
            ProduceAtFixedRateAsync(phase.LongTasksPerSecond, duration, current =>
            {
                var properties = CreateProperties(current);
                QueueSdkWork("add_long_task", phase.Name, () => adapter.AddLongTask(current, properties));
            }, cancellationToken),
            ProduceAtFixedRateAsync(phase.UiMutationsPerSecond, duration, _ =>
                asynchronousWork.Add(MutateUiAsync(phase.Name, cancellationToken)), cancellationToken)
        };

        var counts = await Task.WhenAll(producers).ConfigureAwait(false);
        return new GeneratedCounters(counts[0], counts[1], counts[2], counts[3], counts[4], counts[5]);
    }

    private async Task<long> ProduceAtFixedRateAsync(
        double ratePerSecond,
        TimeSpan duration,
        Action<int> produce,
        CancellationToken cancellationToken)
    {
        if (ratePerSecond <= 0)
        {
            await Task.Delay(duration, cancellationToken).ConfigureAwait(false);
            return 0;
        }

        var clock = Stopwatch.StartNew();
        long produced = 0;
        using var timer = new PeriodicTimer(TimeSpan.FromMilliseconds(20));
        while (clock.Elapsed < duration &&
               await timer.WaitForNextTickAsync(cancellationToken).ConfigureAwait(false))
        {
            var expected = (long)Math.Floor(
                Math.Min(clock.Elapsed.TotalSeconds, duration.TotalSeconds) * ratePerSecond);
            while (produced < expected)
            {
                produce(Interlocked.Increment(ref sequence));
                produced++;
            }
        }

        var finalExpected = (long)Math.Floor(duration.TotalSeconds * ratePerSecond);
        while (produced < finalExpected)
        {
            produce(Interlocked.Increment(ref sequence));
            produced++;
        }
        return produced;
    }

    private void QueueSdkWork(string operation, string phase, Action work)
    {
        var item = new SdkWorkItem(operation, phase, Stopwatch.GetTimestamp(), work);
        if (!sdkWorkQueue.Writer.TryWrite(item))
        {
            throw new InvalidOperationException("The SDK workload queue has already completed.");
        }
    }

    private async Task ConsumeSdkWorkAsync()
    {
        await foreach (var item in sdkWorkQueue.Reader.ReadAllAsync().ConfigureAwait(false))
        {
            latency.Record(
                item.Operation + "_producer_queue",
                item.Phase,
                Stopwatch.GetElapsedTime(item.QueuedTimestamp));
            latency.Measure(item.Operation, item.Phase, item.Work);
        }
    }

    private async Task DrainScheduledWorkAsync(CancellationToken cancellationToken)
    {
        CompleteSdkWorkQueue();
        using var drainCancellation = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        drainCancellation.CancelAfter(TimeSpan.FromSeconds(60));
        try
        {
            await Task.WhenAll(sdkWorkers).WaitAsync(drainCancellation.Token).ConfigureAwait(false);
            await Task.WhenAll(asynchronousWork.ToArray()).WaitAsync(drainCancellation.Token).ConfigureAwait(false);
        }
        catch (OperationCanceledException) when (!cancellationToken.IsCancellationRequested)
        {
            throw new TimeoutException("Scheduled workload did not drain within 60 seconds after injection stopped.");
        }
    }

    private void CompleteSdkWorkQueue()
    {
        if (Interlocked.Exchange(ref sdkWorkQueueCompleted, 1) == 0)
        {
            sdkWorkQueue.Writer.TryComplete();
        }
    }

    private async Task SendResourceAsync(int current, string phase, CancellationToken cancellationToken)
    {
        var started = Stopwatch.GetTimestamp();
        try
        {
            using var response = await httpClient.GetAsync(
                new Uri(options.WorkloadUrl, $"/workload-resource?sequence={current}"),
                HttpCompletionOption.ResponseHeadersRead,
                cancellationToken).ConfigureAwait(false);
            _ = response.StatusCode;
        }
        catch (HttpRequestException)
        {
        }
        catch (TaskCanceledException) when (!cancellationToken.IsCancellationRequested)
        {
        }
        finally
        {
            latency.Record("http_resource_roundtrip", phase, Stopwatch.GetElapsedTime(started));
        }
    }

    private async Task MutateUiAsync(string phase, CancellationToken cancellationToken)
    {
        var queued = Stopwatch.GetTimestamp();
        await Dispatcher.InvokeAsync(() =>
        {
            latency.Record("dispatcher_queue", phase, Stopwatch.GetElapsedTime(queued));
            var started = Stopwatch.GetTimestamp();
            var current = Interlocked.Increment(ref sequence);
            var node = uiNodes[current % uiNodes.Count];
            node.Text = $"Node {current:D8}";
            node.Background = (current & 1) == 0 ? Brushes.Honeydew : Brushes.LavenderBlush;
            latency.Record("ui_mutation", phase, Stopwatch.GetElapsedTime(started));
        }, DispatcherPriority.Input, cancellationToken);
    }

    private IReadOnlyDictionary<string, object?> CreateProperties(int current)
    {
        var properties = new Dictionary<string, object?>(profile.FieldCount + 2, StringComparer.Ordinal)
        {
            ["test_run_id"] = options.RunId,
            ["sequence"] = current
        };
        var suffix = current.ToString("D8", System.Globalization.CultureInfo.InvariantCulture);
        for (var index = 0; index < profile.FieldCount; index++)
        {
            var prefix = $"field-{index:D2}-{suffix}-";
            properties[$"synthetic_field_{index:D2}"] = prefix.PadRight(profile.FieldValueLength, 'x');
        }

        return properties;
    }

    private sealed record SdkWorkItem(
        string Operation,
        string Phase,
        long QueuedTimestamp,
        Action Work);
}
