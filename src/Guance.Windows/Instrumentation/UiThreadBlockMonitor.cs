using System.Diagnostics;
using System.Threading;

namespace Guance.Windows;

internal sealed class UiThreadBlockMonitor : IDisposable
{
    private readonly GuanceClient client;
    private readonly SynchronizationContext context;
    private readonly TimeSpan interval;
    private readonly TimeSpan threshold;
    private readonly TimeSpan cooldown;
    private readonly object gate = new();
    private System.Threading.Timer? timer;
    private long? lastReportedAt;
    private readonly WeakReference<UiThreadBlockMonitor> weakSelf;
    private bool disposed;
    private bool probePending;
    private long postedAt;
    private int suppressedCount;

    public UiThreadBlockMonitor(GuanceClient client, SynchronizationContext context, TimeSpan interval, TimeSpan threshold, TimeSpan cooldown)
    {
        this.client = client;
        weakSelf = new(this);
        this.context = context;
        this.interval = interval;
        this.threshold = threshold;
        this.cooldown = cooldown <= TimeSpan.Zero ? TimeSpan.Zero : cooldown;
    }

    public void Start()
    {
        lock (gate)
        {
            if (!disposed) timer ??= new System.Threading.Timer(_ => Probe(), null, interval, interval);
        }
    }

    public void Dispose()
    {
        lock (gate)
        {
            disposed = true;
            timer?.Dispose();
            timer = null;
        }
    }

    private void Probe()
    {
        lock (gate)
        {
            if (disposed || probePending) return;
            probePending = true;
            postedAt = Stopwatch.GetTimestamp();
        }
        try
        {
            context.Post(static state =>
            {
                if (((WeakReference<UiThreadBlockMonitor>)state!).TryGetTarget(out var monitor))
                    monitor.OnProbe();
            }, weakSelf);
        }
        catch (InvalidOperationException)
        {
            // The UI dispatcher may already be shutting down.
            lock (gate) probePending = false;
        }
    }

    private void OnProbe()
    {
        long postedAt;
        lock (gate)
        {
            if (disposed) return;
            postedAt = this.postedAt;
            probePending = false;
        }
        var elapsedTicks = Stopwatch.GetTimestamp() - postedAt;
        var elapsed = TimeSpan.FromSeconds((double)elapsedTicks / Stopwatch.Frequency);
        if (elapsed >= threshold)
        {
            var now = Clock.Timestamp();
            int suppressed;
            lock (gate)
            {
                if (cooldown > TimeSpan.Zero && lastReportedAt is not null && Clock.ElapsedSince(lastReportedAt.Value) < cooldown)
                {
                    suppressedCount++;
                    return;
                }

                suppressed = suppressedCount;
                suppressedCount = 0;
                lastReportedAt = now;
            }

            client.AddLongTask(
                elapsed,
                $"UI thread message loop delay: delayed_ms={elapsed.TotalMilliseconds:F0}; threshold_ms={threshold.TotalMilliseconds:F0}",
                new Dictionary<string, object?>
                {
                    [RumConstants.LongTaskSource] = "ui_thread_block_monitor",
                    [RumConstants.LongTaskDelay] = Clock.DurationNanoseconds(elapsed),
                    [RumConstants.LongTaskThreshold] = Clock.DurationNanoseconds(threshold),
                    [RumConstants.LongTaskCooldown] = Clock.DurationNanoseconds(cooldown),
                    [RumConstants.LongTaskSuppressedCount] = suppressed
                });
        }
    }
}
