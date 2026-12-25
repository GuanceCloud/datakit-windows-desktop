using System.Diagnostics;
using System.Net.Http;
using System.Runtime.CompilerServices;
using Guance.Windows.Queue;
using Guance.Windows.Transport;
using Xunit;
using Xunit.Abstractions;

namespace Guance.Windows.Tests;

[Collection(nameof(ShutdownTests))]
public sealed class ResourceCapacityTests
{
    private const int Capacity = 4096;
    private const string Url = "https://example.test/resource";
    private readonly ITestOutputHelper output;

    public ResourceCapacityTests(ITestOutputHelper output) => this.output = output;

    private static GuanceClient Client(MemoryRumQueue? queue = null, float sample = 100) => new(
        new GuanceConfig { DatakitUrl = "http://127.0.0.1:1", RumAppId = "capacity", SessionSamplingRate = sample },
        queue ?? new MemoryRumQueue(), new HoldTransport());

    private static void Fill(GuanceClient client, int count)
    {
        for (int i = 0; i < count; i++) client.StartResource(Url, "GET");
    }

    [Fact]
    public async Task MissingStopsStayBoundedAndShutdownClearsAll()
    {
        await using var client = Client();
        var diagnostics = new List<RumDiagnosticEvent>();
        client.DiagnosticEvent += (_, item) =>
        {
            if (item.Source == "resource_capacity") diagnostics.Add(item);
        };
        using var process = Process.GetCurrentProcess();
        for (int i = 1; i <= 5; i++)
        {
            Fill(client, 20000);
            var heap = GC.GetTotalMemory(forceFullCollection: true);
            process.Refresh();
            var counts = client.ResourceDiagnostics;
            output.WriteLine($"starts={i * 20000} active={counts.ActiveResourceCount} peak={counts.ActiveResourcePeakCount} " +
                $"evictions={counts.ResourceCapacityEvictionCount} managed_heap={heap} private_bytes={process.PrivateMemorySize64}");
            Assert.Equal(new ResourceStoreSnapshot(Capacity, Capacity, i * 20000 - Capacity), counts);
        }
        var snapshot = client.GetDiagnosticsSnapshot();
        await client.ShutdownAsync();
        client.StartResource(Url, "GET");
        Assert.Equal(0, client.GetDiagnosticsSnapshot().ActiveResourceCount);
        Assert.Equal(Capacity, snapshot.ActiveResourceCount);
        Assert.Equal(0, snapshot.RumEventsEnqueued);
        Assert.Equal(RumDiagnosticLevel.Debug, Assert.Single(diagnostics).Level);
    }

    [Fact]
    public async Task OnlyOldestIsEvictedAndLateFailureIsSilent()
    {
        var queue = new MemoryRumQueue();
        await using var client = Client(queue);
        var first = client.StartResource(Url, "GET");
        var second = client.StartResource(Url, "GET");
        Fill(client, Capacity - 2);
        var latest = client.StartResource(Url, "POST", new Dictionary<string, object?> { ["marker"] = "latest" });
        client.StopResource(first, 500, errorStack: "late");
        client.CancelResource(first);
        Assert.Equal(0, client.GetDiagnosticsSnapshot().RumEventsEnqueued);
        client.StopResource(latest, 200);
        client.StopResource(latest, 500);
        client.StopResource(new string(second.ToCharArray()), 200);
        var events = await queue.PeekAsync(10, default);
        Assert.Equal(2, events.Count);
        Assert.Contains(latest, events[0].Line);
        Assert.Contains("marker", events[0].Line);
        Assert.Contains(second, events[1].Line);
        Assert.Equal(Capacity - 2, client.GetDiagnosticsSnapshot().ActiveResourceCount);
    }

    [Fact]
    public async Task DiagnosticRequestsShareTheManualAndHandlerBudget()
    {
        await using var client = Client();
        using var observer = new HttpDiagnosticObserver(client);
        using var request = new HttpRequestMessage(HttpMethod.Get, Url);
        using var response = new HttpResponseMessage(System.Net.HttpStatusCode.OK);
        var payload = new { Request = request, Response = response };
        observer.OnNext(new KeyValuePair<string, object?>("System.Net.Http.HttpRequestOut.Start", payload));
        Fill(client, Capacity - 1);
        using var http = new HttpMessageInvoker(new RumHttpMessageHandler(client, new SuccessHandler()));
        using var manualRequest = new HttpRequestMessage(HttpMethod.Get, Url);
        using var result = await http.SendAsync(manualRequest, default);
        Assert.True(result.IsSuccessStatusCode);
        observer.OnNext(new KeyValuePair<string, object?>("System.Net.Http.HttpRequestOut.Stop", payload));
        Assert.Equal(1, client.GetDiagnosticsSnapshot().RumEventsEnqueued);
        Assert.Equal(Capacity - 1, client.GetDiagnosticsSnapshot().ActiveResourceCount);
    }

    [Fact]
    public async Task LiveDiagnosticRequestsAreBoundedAndDisposedPerObserver()
    {
        await using var client = Client();
        using var observer = new HttpDiagnosticObserver(client);
        using var other = new HttpDiagnosticObserver(client);
        var requests = new List<HttpRequestMessage>();
        try
        {
            for (int i = 0; i <= Capacity; i++)
            {
                var request = new HttpRequestMessage(HttpMethod.Get, Url);
                requests.Add(request);
                var start = new KeyValuePair<string, object?>("System.Net.Http.HttpRequestOut.Start", new { Request = request });
                var owner = i == Capacity ? other : observer;
                owner.OnNext(start);
                owner.OnNext(start);
            }
            GC.Collect();
            Assert.Equal(new ResourceStoreSnapshot(Capacity, Capacity, 1), client.ResourceDiagnostics);
            observer.OnNext(new KeyValuePair<string, object?>("System.Net.Http.Exception",
                new { Request = requests[0], Exception = new HttpRequestException("late") }));
            Assert.Equal(0, client.GetDiagnosticsSnapshot().RumEventsEnqueued);
            observer.Dispose();
            Assert.Equal(1, client.GetDiagnosticsSnapshot().ActiveResourceCount);
            await client.ShutdownAsync();
            Assert.Equal(0, client.GetDiagnosticsSnapshot().ActiveResourceCount);
        }
        finally
        {
            foreach (var request in requests) request.Dispose();
        }
    }

    [Fact]
    public async Task SustainedDiagnosticOverflowDoesNotRebuildTheIndexPerRequest()
    {
        await using var client = Client();
        using var observer = new HttpDiagnosticObserver(client);
        const int additional = 1024;
        var requests = new List<HttpRequestMessage>(Capacity + additional);
        try
        {
            for (int i = 0; i < Capacity + additional; i++)
                requests.Add(new HttpRequestMessage(HttpMethod.Get, Url));

            void Start(int i) => observer.OnNext(new KeyValuePair<string, object?>(
                "System.Net.Http.HttpRequestOut.Start", new { Request = requests[i] }));
            for (int i = 0; i < Capacity; i++) Start(i);
            var before = GC.GetAllocatedBytesForCurrentThread();
            for (int i = Capacity; i < requests.Count; i++) Start(i);
            var allocated = GC.GetAllocatedBytesForCurrentThread() - before;
            output.WriteLine($"additional={additional} allocated_bytes={allocated}");
            Assert.Equal(new ResourceStoreSnapshot(Capacity, Capacity, additional), client.ResourceDiagnostics);
            // Allow 16 KiB per start, well below copying a 4,096-entry index each time.
            Assert.True(allocated < additional * 16 * 1024, $"Allocated {allocated} bytes during overflow");
        }
        finally
        {
            foreach (var request in requests) request.Dispose();
        }
    }

    [Fact]
    public async Task ConcurrentStartsAndStopsShareOneLimit()
    {
        await using var client = Client(sample: 0);
        using var ready = new Barrier(2);
        void Run()
        {
            ready.SignalAndWait();
            for (int i = 0; i < 10000; ++i)
            {
                var id = client.StartResource(Url, "GET");
                if (i % 2 == 0) client.StopResource(id, 200);
            }
        }
        var other = new Thread(Run);
        other.Start();
        Run();
        other.Join();
        Assert.Equal(Capacity, client.GetDiagnosticsSnapshot().ActiveResourceCount);
        Assert.Equal(Capacity, client.ResourceDiagnostics.ActiveResourcePeakCount);
    }

    [Fact]
    public async Task PairedChurnPreservesLongRunningRequest()
    {
        await using var client = Client(sample: 0);
        var stream = client.StartResource(Url, "GET");
        for (int i = 0; i < 100000; ++i)
        {
            var id = client.StartResource(Url, "GET");
            client.StopResource(id, 200);
        }
        Assert.Equal(1, client.GetDiagnosticsSnapshot().ActiveResourceCount);
        client.StopResource(stream, 200);
        Assert.Equal(0, client.GetDiagnosticsSnapshot().ActiveResourceCount);
        Assert.Equal(100001, client.GetDiagnosticsSnapshot().RumEventsDroppedBySampling);
        Assert.Equal(new ResourceStoreSnapshot(0, 2, 0), client.ResourceDiagnostics);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference StartTransient(HttpDiagnosticObserver observer)
    {
        var request = new HttpRequestMessage(HttpMethod.Get, Url);
        observer.OnNext(new KeyValuePair<string, object?>("System.Net.Http.HttpRequestOut.Start", new { Request = request }));
        return new WeakReference(request);
    }

    [Fact]
    public async Task AbandonedObservationReleasesItsIdWithoutAnotherStoreOperation()
    {
        await using var client = Client();
        using var observer = new HttpDiagnosticObserver(client);
        var store = new ActiveResourceStore();
        var (request, id) = AddObservation(store, observer);
        GC.Collect();
        GC.WaitForPendingFinalizers();
        GC.Collect();
        // Check before Snapshot or Close can prune the order index.
        Assert.False(request.IsAlive);
        Assert.False(id.IsAlive);
        Assert.Equal(new ResourceStoreSnapshot(0, 1, 0), store.Snapshot());
        store.Close();
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static (WeakReference Request, WeakReference Id) AddObservation(
        ActiveResourceStore store, HttpDiagnosticObserver observer)
    {
        var request = new HttpRequestMessage(HttpMethod.Get, Url);
        var id = Guid.NewGuid().ToString("N");
        var resource = new GuanceClient.ActiveResource(id, Url, "GET", null, null, 0, Stopwatch.StartNew(), null);
        store.Add(request, observer, new HttpDiagnosticObserver.ActiveHttpResource(observer.Identity, resource, null, null, 0));
        return (new WeakReference(request), new WeakReference(id));
    }

    [Fact]
    public async Task CollectedRequestReleasesCapacityBeforeEvictingLiveRequests()
    {
        await using var client = Client();
        using var observer = new HttpDiagnosticObserver(client);
        var stream = client.StartResource(Url, "GET");
        var transient = StartTransient(observer);
        Fill(client, Capacity - 2);
        GC.Collect();
        GC.WaitForPendingFinalizers();
        GC.Collect();
        Assert.False(transient.IsAlive);
        client.StartResource(Url, "GET");
        client.StopResource(stream, 200);
        Assert.Equal(1, client.GetDiagnosticsSnapshot().RumEventsEnqueued);
        Assert.Equal(Capacity - 1, client.GetDiagnosticsSnapshot().ActiveResourceCount);
        Assert.Equal(0, client.ResourceDiagnostics.ResourceCapacityEvictionCount);
    }

    private sealed class SuccessHandler : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken token) =>
            Task.FromResult(new HttpResponseMessage(System.Net.HttpStatusCode.OK));
    }

    private sealed class HoldTransport : IDatawayTransport
    {
        public Task<SendResult> SendAsync(IReadOnlyList<QueuedRumEvent> events, CancellationToken token) =>
            Task.FromResult(SendResult.Retry(500, "retain test events"));
        public void Dispose() { }
    }
}
