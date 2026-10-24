using System.Collections.Concurrent;
using System.IO;
using Guance.Windows.Queue;
using Guance.Windows.SessionReplay;
using Guance.Windows.Transport;
using Xunit;

namespace Guance.Windows.Tests;

public sealed class NetworkStateProviderTests
{
    [Fact]
    public void CurrentNetworkType_DetectsOnceAndReturnsCachedValue()
    {
        var detector = new SequenceNetworkTypeDetector(() => "wifi");
        var changeSource = new TestNetworkChangeSource();

        using var provider = new NetworkStateProvider(
            detector,
            changeSource,
            TimeSpan.FromMilliseconds(25));

        Assert.Equal("wifi", provider.CurrentNetworkType);
        for (var index = 0; index < 100; index++)
        {
            Assert.Equal("wifi", provider.CurrentNetworkType);
        }

        Assert.Equal(1, detector.DetectCount);
        Assert.Equal(1, changeSource.AddressSubscriberCount);
        Assert.Equal(1, changeSource.AvailabilitySubscriberCount);
    }

    [Fact]
    public async Task ChangeNotificationBurst_RefreshesOnceAndPublishesNewValue()
    {
        var detector = new SequenceNetworkTypeDetector(
            () => "wifi",
            () => "ethernet");
        var changeSource = new TestNetworkChangeSource();
        using var provider = new NetworkStateProvider(
            detector,
            changeSource,
            TimeSpan.FromMilliseconds(40));

        for (var index = 0; index < 10; index++)
        {
            changeSource.RaiseAddressChanged();
            changeSource.RaiseAvailabilityChanged();
        }

        await WaitUntilAsync(() => detector.DetectCount >= 2);
        await Task.Delay(120);

        Assert.Equal(2, detector.DetectCount);
        Assert.Equal("ethernet", provider.CurrentNetworkType);
    }

    [Fact]
    public async Task RefreshFailure_PreservesLastKnownValue()
    {
        var detector = new SequenceNetworkTypeDetector(
            () => "wifi",
            () => throw new InvalidOperationException("adapter query failed"));
        var changeSource = new TestNetworkChangeSource();
        using var provider = new NetworkStateProvider(
            detector,
            changeSource,
            TimeSpan.FromMilliseconds(25));

        changeSource.RaiseAddressChanged();
        await WaitUntilAsync(() => detector.DetectCount >= 2);

        Assert.Equal("wifi", provider.CurrentNetworkType);
    }

    [Fact]
    public void InitialFailure_UsesUnknownWithoutEscaping()
    {
        var detector = new SequenceNetworkTypeDetector(
            () => throw new PlatformNotSupportedException("network APIs unavailable"));

        using var provider = new NetworkStateProvider(
            detector,
            new TestNetworkChangeSource(),
            TimeSpan.FromMilliseconds(25));

        Assert.Equal("unknown", provider.CurrentNetworkType);
        Assert.Equal(1, detector.DetectCount);
    }

    [Fact]
    public async Task Dispose_UnsubscribesAndStopsRefreshes()
    {
        var detector = new SequenceNetworkTypeDetector(() => "wifi", () => "ethernet");
        var changeSource = new TestNetworkChangeSource();
        var provider = new NetworkStateProvider(
            detector,
            changeSource,
            TimeSpan.FromMilliseconds(25));

        provider.Dispose();
        changeSource.RaiseAddressChanged();
        changeSource.RaiseAvailabilityChanged();
        await Task.Delay(75);

        Assert.Equal(1, detector.DetectCount);
        Assert.Equal(0, changeSource.AddressSubscriberCount);
        Assert.Equal(0, changeSource.AvailabilitySubscriberCount);
    }

    [Fact]
    public void ProcessNetworkState_ReturnsOneProcessWideProvider()
    {
        Assert.Same(ProcessNetworkState.Shared, ProcessNetworkState.Shared);
    }

    [Fact]
    public async Task MultipleClients_UseOneCachedStateForRumAndLogEvents()
    {
        var detector = new SequenceNetworkTypeDetector(() => "wifi");
        var changeSource = new TestNetworkChangeSource();
        using var provider = new NetworkStateProvider(
            detector,
            changeSource,
            TimeSpan.FromMilliseconds(25));
        var firstRumQueue = new CapturingRumQueue();
        var firstLogQueue = new CapturingLogQueue();
        var secondRumQueue = new CapturingRumQueue();
        var secondLogQueue = new CapturingLogQueue();

        await using (var firstClient = CreateClient(provider, firstRumQueue, firstLogQueue))
        await using (var secondClient = CreateClient(provider, secondRumQueue, secondLogQueue))
        {
            for (var index = 0; index < 10; index++)
            {
                firstClient.AddAction($"first-{index}", "custom", TimeSpan.FromMilliseconds(1));
                firstClient.AddLog($"first-{index}", LogStatus.Info);
                secondClient.AddAction($"second-{index}", "custom", TimeSpan.FromMilliseconds(1));
                secondClient.AddLog($"second-{index}", LogStatus.Info);
            }
        }

        Assert.Equal(1, detector.DetectCount);
        Assert.Equal(1, changeSource.AddressSubscriberCount);
        Assert.Equal(1, changeSource.AvailabilitySubscriberCount);
        Assert.Equal(20, firstRumQueue.Lines.Count + secondRumQueue.Lines.Count);
        Assert.Equal(20, firstLogQueue.Lines.Count + secondLogQueue.Lines.Count);
        Assert.All(firstRumQueue.Lines.Concat(secondRumQueue.Lines), line =>
            Assert.Contains("network_type=wifi", line, StringComparison.Ordinal));
        Assert.All(firstLogQueue.Lines.Concat(secondLogQueue.Lines), line =>
            Assert.Contains("network_type=wifi", line, StringComparison.Ordinal));
    }

    [Fact]
    public async Task RefreshedState_AppearsOnLaterRumAndLogEvents()
    {
        var detector = new SequenceNetworkTypeDetector(() => "wifi", () => "ethernet");
        var changeSource = new TestNetworkChangeSource();
        using var provider = new NetworkStateProvider(
            detector,
            changeSource,
            TimeSpan.FromMilliseconds(25));
        var rumQueue = new CapturingRumQueue();
        var logQueue = new CapturingLogQueue();

        await using var client = CreateClient(provider, rumQueue, logQueue);
        client.AddAction("before-change", "custom", TimeSpan.FromMilliseconds(1));
        client.AddLog("before-change", LogStatus.Info);

        changeSource.RaiseAvailabilityChanged();
        await WaitUntilAsync(() => detector.DetectCount >= 2);

        client.AddAction("after-change", "custom", TimeSpan.FromMilliseconds(1));
        client.AddLog("after-change", LogStatus.Info);

        Assert.Equal(2, detector.DetectCount);
        Assert.Contains("network_type=wifi", rumQueue.Lines.First(), StringComparison.Ordinal);
        Assert.Contains("network_type=ethernet", rumQueue.Lines.Last(), StringComparison.Ordinal);
        Assert.Contains("network_type=wifi", logQueue.Lines.First(), StringComparison.Ordinal);
        Assert.Contains("network_type=ethernet", logQueue.Lines.Last(), StringComparison.Ordinal);
    }

    private static GuanceClient CreateClient(
        INetworkStateProvider networkState,
        IRumQueue rumQueue,
        ILogQueue logQueue)
    {
        return new GuanceClient(
            new GuanceConfig
            {
                DatakitUrl = "http://127.0.0.1:9529",
                RumAppId = "network-state-test",
                CacheDirectory = Path.Combine(
                    Path.GetTempPath(),
                    "guance-network-state-tests",
                    Guid.NewGuid().ToString("N")),
                SampleRate = 1,
                FlushInterval = TimeSpan.FromHours(1),
                Logging = new LogConfig
                {
                    EnableCustomLog = true,
                    SampleRate = 1
                }
            },
            rumQueue,
            new RetryRumTransport(),
            new DisabledSessionReplayQueue(),
            new RetryReplayTransport(),
            logQueue: logQueue,
            logTransport: new RetryLogTransport(),
            networkState: networkState);
    }

    private static async Task WaitUntilAsync(Func<bool> condition)
    {
        var timeout = DateTime.UtcNow + TimeSpan.FromSeconds(2);
        while (!condition() && DateTime.UtcNow < timeout)
        {
            await Task.Delay(10);
        }

        Assert.True(condition(), "Timed out waiting for the network-state refresh.");
    }

    private sealed class SequenceNetworkTypeDetector(params Func<string>[] detections) : INetworkTypeDetector
    {
        private readonly Queue<Func<string>> detections = new(detections);
        private readonly object gate = new();
        private string lastValue = "unknown";
        private int detectCount;

        public int DetectCount => Volatile.Read(ref detectCount);

        public string Detect()
        {
            Interlocked.Increment(ref detectCount);
            lock (gate)
            {
                if (detections.Count == 0)
                {
                    return lastValue;
                }

                lastValue = detections.Dequeue()();
                return lastValue;
            }
        }
    }

    private sealed class TestNetworkChangeSource : INetworkChangeSource
    {
        private EventHandler? addressChanged;
        private EventHandler? availabilityChanged;

        public int AddressSubscriberCount => addressChanged?.GetInvocationList().Length ?? 0;
        public int AvailabilitySubscriberCount => availabilityChanged?.GetInvocationList().Length ?? 0;

        public event EventHandler? NetworkAddressChanged
        {
            add => addressChanged += value;
            remove => addressChanged -= value;
        }

        public event EventHandler? NetworkAvailabilityChanged
        {
            add => availabilityChanged += value;
            remove => availabilityChanged -= value;
        }

        public void RaiseAddressChanged() => addressChanged?.Invoke(this, EventArgs.Empty);
        public void RaiseAvailabilityChanged() => availabilityChanged?.Invoke(this, EventArgs.Empty);
    }

    private sealed class CapturingRumQueue : IRumQueue
    {
        public ConcurrentQueue<string> Lines { get; } = new();

        public Task<BatchAppendResult> EnqueueAsync(string line, CancellationToken cancellationToken)
        {
            Lines.Enqueue(line);
            return Task.FromResult(BatchAppendResult.Buffered);
        }

        public ValueTask DisposeAsync() => ValueTask.CompletedTask;
    }

    private sealed class CapturingLogQueue : ILogQueue
    {
        public ConcurrentQueue<string> Lines { get; } = new();

        public Task<BatchAppendResult> EnqueueAsync(string line, CancellationToken cancellationToken)
        {
            Lines.Enqueue(line);
            return Task.FromResult(BatchAppendResult.Buffered);
        }

        public ValueTask DisposeAsync() => ValueTask.CompletedTask;
    }

    private sealed class RetryRumTransport : IDatawayTransport
    {
        public Task<SendResult> SendAsync(
            IReadOnlyList<QueuedRumEvent> events,
            CancellationToken cancellationToken) =>
            Task.FromResult(SendResult.Retry(500, "hold for assertions"));

        public void Dispose()
        {
        }
    }

    private sealed class RetryLogTransport : ILogTransport
    {
        public Task<SendResult> SendAsync(
            IReadOnlyList<QueuedLogEvent> events,
            CancellationToken cancellationToken) =>
            Task.FromResult(SendResult.Retry(500, "hold for assertions"));

        public void Dispose()
        {
        }
    }

    private sealed class RetryReplayTransport : ISessionReplayTransport
    {
        public Task<SendResult> SendAsync(
            QueuedSessionReplaySegment segment,
            CancellationToken cancellationToken) =>
            Task.FromResult(SendResult.Retry(500, "hold for assertions"));

        public void Dispose()
        {
        }
    }
}
