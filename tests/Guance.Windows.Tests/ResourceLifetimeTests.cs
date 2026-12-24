using System.Diagnostics;
using System.IO;
using System.Net.Http;
using System.Reflection;
using System.Runtime.CompilerServices;
using Guance.Windows.Queue;
using Guance.Windows.SessionReplay;
using Guance.Windows.Transport;
using Xunit;

namespace Guance.Windows.Tests;

[Collection(nameof(ShutdownTests))]
public sealed class ResourceLifetimeTests
{
    private static GuanceClient Client() => new(
        new GuanceConfig { DatakitUrl = "http://127.0.0.1:1", RumAppId = "resources" },
        new MemoryRumQueue(), new HoldTransport());

    [Fact]
    public async Task WebViewDetachDuringSubscriptionLeavesNoHandlers()
    {
        await using var client = Client();
        using var manager = new WebViewInstrumentationManager(client);
        var view = new View();
        view.CoreWebView2.DuringSubscribe = () => manager.Detach(view);
        manager.Attach(view);
        Assert.Equal(0, view.CoreWebView2.Handlers);
        Assert.Equal(0, view.CoreWebView2.Scripts);
    }

    [Fact]
    public async Task WebViewOffThreadDisposeRemovesHandlersAndScriptOnOwnerThread()
    {
        await using var client = Client();
        using var manager = new WebViewInstrumentationManager(client);
        var context = new DelayedContext();
        var original = SynchronizationContext.Current;
        var view = new View();
        try
        {
            SynchronizationContext.SetSynchronizationContext(context);
            manager.Attach(view);
            Assert.Equal(4, view.CoreWebView2.Handlers);
            Assert.Equal(1, view.CoreWebView2.Scripts);
            var thread = new Thread(manager.Dispose);
            thread.Start();
            Assert.True(thread.Join(TimeSpan.FromSeconds(5)));
            context.RunAll();
            Assert.Equal(0, view.CoreWebView2.Handlers);
            Assert.Equal(0, view.CoreWebView2.Scripts);
        }
        finally { SynchronizationContext.SetSynchronizationContext(original); }
    }

    [Fact]
    public async Task WebViewWithoutAnUnloadEventCanBeCollected()
    {
        await using var client = Client();
        using var manager = new WebViewInstrumentationManager(client);
        var view = AttachTransient(manager);
        Collect(view);
        GC.KeepAlive(manager);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference AttachTransient(WebViewInstrumentationManager manager)
    {
        var control = new View();
        manager.Attach(control);
        return new WeakReference(control);
    }

    [Fact]
    public async Task HttpObserverCancelsOutstandingResourcesAndIgnoresLateListeners()
    {
        await using var client = Client();
        using var observer = new HttpDiagnosticObserver(client);
        using var request = new HttpRequestMessage(HttpMethod.Get, "https://example.invalid/test");
        observer.OnNext(new KeyValuePair<string, object?>("System.Net.Http.HttpRequestOut.Start", new { Request = request }));
        Assert.Equal(1, client.GetDiagnosticsSnapshot().ActiveResourceCount);
        observer.Dispose();
        Assert.Equal(0, client.GetDiagnosticsSnapshot().ActiveResourceCount);
        using var listener = new DiagnosticListener("HttpHandlerDiagnosticListener");
        observer.OnNext(listener);
        listener.Write("System.Net.Http.HttpRequestOut.Start", new { Request = request });
        Assert.Equal(0, client.GetDiagnosticsSnapshot().ActiveResourceCount);
        Assert.Equal(0, client.GetDiagnosticsSnapshot().RumEventsEnqueued);
    }

    [Fact]
    public async Task HttpObserverDoesNotRootAbandonedRequestOrItsResource()
    {
        await using var client = Client();
        using var observer = new HttpDiagnosticObserver(client);
        var request = StartTransient(observer);
        Collect(request);
        Assert.Equal(0, client.GetDiagnosticsSnapshot().ActiveResourceCount);
        GC.KeepAlive(observer);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference StartTransient(HttpDiagnosticObserver observer)
    {
        var request = new HttpRequestMessage(HttpMethod.Get, "https://example.invalid/test");
        observer.OnNext(new KeyValuePair<string, object?>("System.Net.Http.HttpRequestOut.Start", new { Request = request }));
        return new WeakReference(request);
    }

    private static void Collect(WeakReference reference)
    {
        GC.Collect();
        GC.WaitForPendingFinalizers();
        GC.Collect();
        Assert.False(reference.IsAlive);
    }

    [Theory]
    [InlineData(100)]
    [InlineData(1)]
    public async Task DelayedUiProbeIsBoundedAndSilentAfterDispose(int ticks)
    {
        await using var client = Client();
        var context = new DelayedContext();
        using var monitor = new UiThreadBlockMonitor(client, context, TimeSpan.FromSeconds(1), TimeSpan.Zero, TimeSpan.Zero);
        var probe = typeof(UiThreadBlockMonitor).GetMethod("Probe", BindingFlags.Instance | BindingFlags.NonPublic)!;
        for (int i = 0; i < ticks; i++) probe.Invoke(monitor, null);
        Assert.Equal(1, context.Count);
        monitor.Dispose();
        context.RunAll();
        Assert.Equal(0, client.GetDiagnosticsSnapshot().RumEventsEnqueued);
        probe.Invoke(monitor, null);
        Assert.Equal(0, context.Count);
    }

    [Fact]
    public async Task ConcurrentWakeIsCoalesced()
    {
        // Stop the consumer so every pair races for exactly one available signal.
        await using var scheduler = new UploadScheduler(new UploadOptions(), Array.Empty<UploadChannel>(), new CancellationToken(true));
        var signal = (SemaphoreSlim)typeof(UploadScheduler).GetField("wakeSignal", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(scheduler)!;
        using var start = new Barrier(2);
        int errors = 0;
        void WakeLoop()
        {
            for (int i = 0; i < 3000; ++i)
            {
                start.SignalAndWait();
                try { scheduler.Wake(); }
                catch (SemaphoreFullException) { Interlocked.Increment(ref errors); }
                start.SignalAndWait();
                signal.Wait(0);
            }
        }
        var other = new Thread(WakeLoop);
        other.Start();
        WakeLoop();
        other.Join();
        Assert.Equal(0, errors);
    }

    [Fact]
    public async Task LateWakeAndRepeatedDisposeAreSafe()
    {
        var scheduler = new UploadScheduler(new UploadOptions(), Array.Empty<UploadChannel>(), default);
        await scheduler.DisposeAsync();
        scheduler.Wake();
        await scheduler.DisposeAsync();
    }

    [Theory]
    [InlineData("client")]
    [InlineData("replay")]
    public void FailedConstructionReleasesFileOwnersImmediately(string component)
    {
        var root = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        var first = new TrackingHandler();
        var calls = 0;
        var config = new GuanceConfig
        {
            DatakitUrl = "http://127.0.0.1:1", RumAppId = "construction", CacheDirectory = root,
            Logging = new LogConfig { EnableCustomLog = true },
            SessionReplay = new RumSessionReplayConfig { Enabled = true },
            HttpMessageHandlerFactory = () => component == "client" && ++calls == 1
                ? first : throw new InvalidOperationException("factory")
        };
        try
        {
            if (component == "client")
                Assert.Throws<InvalidOperationException>(() => new GuanceClient(config));
            else
                Assert.Throws<InvalidOperationException>(() => ((ISessionReplayRuntimeFactory)new SessionReplayRuntimeFactory()).Create(config, null, null));
            Assert.Empty(Directory.EnumerateFiles(root, "owner.lock", SearchOption.AllDirectories));
            if (component == "client") Assert.Equal(1, first.Disposals);
        }
        finally
        {
            try { Directory.Delete(root, true); } catch (IOException) { }
        }
    }

    [Theory]
    [InlineData(true)]
    [InlineData(false)]
    public void InvalidTimeoutReleasesHandler(bool replay)
    {
        var handler = new TrackingHandler();
        var config = new GuanceConfig { HttpMessageHandlerFactory = () => handler, HttpTimeout = TimeSpan.Zero };
        if (replay) Assert.Throws<ArgumentOutOfRangeException>(() => new SessionReplayTransport(config));
        else Assert.Throws<ArgumentOutOfRangeException>(() => new DatawayTransport(config));
        Assert.Equal(1, handler.Disposals);
    }

    [Fact]
    public async Task FailedReplayFlushStillDisposesQueueAndTransport()
    {
        var queue = new ThrowingReplayQueue();
        var transport = new HoldTransport();
        var runtime = new SessionReplayRuntime(new GuanceConfig
        {
            SessionReplay = new RumSessionReplayConfig { Enabled = true, SamplingRate = 100 }
        }, queue, transport);
        runtime.CaptureViewEnd(new SessionReplayContext("app", "s", "v", "svc", "prod", "1", "sdk", "1"));
        var error = await Assert.ThrowsAsync<IOException>(() => runtime.DisposeAsync().AsTask());
        Assert.Equal("write failed", error.Message);
        Assert.Equal(1, transport.Disposals);
        Assert.Equal(1, queue.Disposals);
    }

    [Fact]
    public async Task CacheQuotaChangesOnlyAfterLastStoreCloses()
    {
        var root = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        BatchFileStore Open(int limit) => new(new GuanceConfig
        {
            DatakitUrl = "http://127.0.0.1:1", RumAppId = "quota", CacheDirectory = root,
            Cache = new CacheOptions { MaxFiles = limit, MaxBatchItems = 1 }
        }, BatchStreamKind.Rum, "text/plain", true, CacheAdmissionPolicy.DiscardNew);
        try
        {
            await using (var first = Open(1))
            await using (var peer = Open(10))
            {
                Assert.True((await first.AppendLineAsync("a", default)).Accepted);
                await first.DisposeAsync();
                Assert.False((await peer.AppendLineAsync("b", default)).Accepted);
            }
            await using var reopened = Open(10);
            Assert.True((await reopened.AppendLineAsync("c", default)).Accepted);
            Assert.Equal(2, reopened.GetUsageSnapshot().FileCount);
        }
        finally { Directory.Delete(root, true); }
    }

    private sealed class DelayedContext : SynchronizationContext
    {
        private readonly Queue<(SendOrPostCallback Callback, object? State)> pending = new();
        public int Count => pending.Count;
        public override void Post(SendOrPostCallback callback, object? state) => pending.Enqueue((callback, state));
        public void RunAll()
        {
            while (pending.TryDequeue(out var item)) item.Callback(item.State);
        }
    }

    private sealed class View
    {
        public Core CoreWebView2 { get; } = new();
    }

    private sealed class Core
    {
        private readonly int threadId = Environment.CurrentManagedThreadId;
        public Action? DuringSubscribe;
        public int Handlers;
        public int Scripts;
        private void Removed()
        {
            if (Environment.CurrentManagedThreadId != threadId) throw new InvalidOperationException("wrong thread");
            Handlers--;
        }
        public event EventHandler WebMessageReceived { add { Handlers++; DuringSubscribe?.Invoke(); } remove => Removed(); }
        public event EventHandler NavigationStarting { add => Handlers++; remove => Removed(); }
        public event EventHandler NavigationCompleted { add => Handlers++; remove => Removed(); }
        public event EventHandler ProcessFailed { add => Handlers++; remove => Removed(); }
        public Task<string> AddScriptToExecuteOnDocumentCreatedAsync(string script) { Scripts++; return Task.FromResult("id"); }
        public void RemoveScriptToExecuteOnDocumentCreated(string id)
        {
            if (Environment.CurrentManagedThreadId != threadId) throw new InvalidOperationException("wrong thread");
            Scripts--;
        }
    }

    private sealed class TrackingHandler : HttpMessageHandler
    {
        public int Disposals;
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken token) => throw new NotSupportedException();
        protected override void Dispose(bool disposing)
        {
            if (disposing) Disposals++;
            base.Dispose(disposing);
        }
    }

    private sealed class ThrowingReplayQueue : ISessionReplayQueue
    {
        public int Disposals;
        public Task<BatchAppendResult> EnqueueAsync(string contentType, byte[] body, CancellationToken token) =>
            Task.FromException<BatchAppendResult>(new IOException("write failed"));
        public ValueTask DisposeAsync() { Disposals++; return default; }
    }

    private sealed class HoldTransport : IDatawayTransport, ISessionReplayTransport
    {
        public int Disposals;
        public Task<SendResult> SendAsync(IReadOnlyList<QueuedRumEvent> events, CancellationToken token) =>
            Task.FromResult(SendResult.Retry(500, "retain test events"));
        public Task<SendResult> SendAsync(QueuedSessionReplaySegment segment, CancellationToken token) =>
            throw new NotSupportedException();
        public void Dispose() => Disposals++;
    }
}
