using System.Diagnostics;
using System.IO;
using System.Net;
using System.Net.Http;
using Guance.Windows.Queue;
using Guance.Windows.Transport;
using Xunit;

namespace Guance.Windows.Tests;

[CollectionDefinition(nameof(ShutdownTests), DisableParallelization = true)]
public sealed class ShutdownTestCollection { }

[Collection(nameof(ShutdownTests))]
public sealed class ShutdownTests
{
    [Fact]
    public async Task SdkShutdownDetachesAndReleasesCurrentClient()
    {
        var cache = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        var handlers = new List<TrackingHandler>();
        var client = GuanceSdk.Init(new GuanceConfig
        {
            DatakitUrl = "http://127.0.0.1:9529", RumAppId = "shutdown", CacheDirectory = cache,
            SessionReplay = new RumSessionReplayConfig { Enabled = true },
            HttpMessageHandlerFactory = () =>
            {
                var handler = new TrackingHandler();
                handlers.Add(handler);
                return handler;
            }
        });
        try
        {
            GuanceSdk.EnableAutomaticInstrumentation(new AutomaticInstrumentationOptions
            {
                EnableWpf = false, EnableWinForms = false, EnableAppLaunch = false, EnableUiThreadBlock = false
            });
            await GuanceSdk.ShutdownAsync();
            using var listener = new DiagnosticListener("HttpHandlerDiagnosticListener");
            using var request = new HttpRequestMessage(HttpMethod.Get, "https://example.invalid/after");
            listener.Write("System.Net.Http.HttpRequestOut.Start", new { Request = request });
            Assert.Equal(0, client.GetDiagnosticsSnapshot().ActiveResourceCount);
            Assert.Throws<InvalidOperationException>(() => GuanceSdk.Client);
            Assert.NotEmpty(handlers);
            Assert.All(handlers, handler => Assert.Equal(1, handler.DisposeCount));
            await GuanceSdk.ShutdownAsync();
            Assert.Throws<ObjectDisposedException>(() => client.EnableAutomaticInstrumentation());
        }
        finally
        {
            await client.DisposeAsync();
            Directory.Delete(cache, recursive: true);
        }
    }

    [Fact]
    public async Task ConcurrentShutdownAndDisposeShareOneFlushAndCleanup()
    {
        var queue = new TestQueue();
        var transport = new TestTransport();
        var client = CreateClient(queue, transport);
        client.StartResource("https://example.invalid/unclosed", "GET");
        var first = client.ShutdownAsync();
        await queue.Started.Task.WaitAsync(TimeSpan.FromSeconds(5));
        var second = client.DisposeAsync().AsTask();
        queue.Finish.SetResult(true);
        await Task.WhenAll(first, second);
        Assert.Equal(1, queue.Seals);
        Assert.Equal(1, queue.Disposals);
        Assert.Equal(1, transport.Disposals);
        Assert.Equal(0, client.GetDiagnosticsSnapshot().ActiveResourceCount);
        await client.DisposeAsync();
        Assert.Equal(1, queue.Disposals);
    }

    [Theory]
    [InlineData(true)]
    [InlineData(false)]
    public async Task FailedFlushStillReleasesOwnedResources(bool cancel)
    {
        var queue = new TestQueue();
        var transport = new TestTransport();
        var client = CreateClient(queue, transport);
        if (!cancel) queue.Finish.SetException(new IOException("seal failure"));
        if (cancel)
        {
            await Assert.ThrowsAnyAsync<OperationCanceledException>(() => client.ShutdownAsync(new CancellationToken(true)));
        }
        else
        {
            await Assert.ThrowsAsync<IOException>(() => client.DisposeAsync().AsTask());
        }
        Assert.Equal(1, queue.Disposals);
        Assert.Equal(1, transport.Disposals);
    }

    private static GuanceClient CreateClient(TestQueue queue, TestTransport transport) => new(
        new GuanceConfig { DatakitUrl = "http://127.0.0.1:9529", RumAppId = "shutdown" }, queue, transport);

    private sealed class TestQueue : IRumQueue
    {
        public readonly TaskCompletionSource<bool> Started = new(TaskCreationOptions.RunContinuationsAsynchronously);
        public readonly TaskCompletionSource<bool> Finish = new(TaskCreationOptions.RunContinuationsAsynchronously);
        public int Seals;
        public int Disposals;
        public Task<BatchAppendResult> EnqueueAsync(string line, CancellationToken token) => Task.FromResult(BatchAppendResult.Buffered);
        public Task<bool> SealAsync(CancellationToken token)
        {
            Seals++;
            Started.TrySetResult(true);
            return Finish.Task;
        }
        public ValueTask DisposeAsync()
        {
            Disposals++;
            return ValueTask.CompletedTask;
        }
    }

    private sealed class TestTransport : IDatawayTransport
    {
        public int Disposals;
        public Task<SendResult> SendAsync(IReadOnlyList<QueuedRumEvent> events, CancellationToken token) =>
            throw new InvalidOperationException("No upload expected.");
        public void Dispose() => Disposals++;
    }

    private sealed class TrackingHandler : HttpMessageHandler
    {
        public int DisposeCount;
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken token) =>
            Task.FromResult(new HttpResponseMessage(HttpStatusCode.OK));
        protected override void Dispose(bool disposing)
        {
            if (disposing) DisposeCount++;
            base.Dispose(disposing);
        }
    }
}
