using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Text.RegularExpressions;
using Guance.Windows.Queue;
using Guance.Windows.Transport;
using Xunit;

namespace Guance.Windows.Tests;

public sealed class ViewLifecycleTests
{
    [Fact]
    public async Task StartAndFlush_PersistsInitialViewWithActionCorrelation()
    {
        var queue = new MemoryRumQueue();
        await using var client = CreateClient(queue);
        client.StartView("Checkout", new Dictionary<string, object?> { ["screen"] = "checkout" });
        client.AddAction("Save", "custom", TimeSpan.FromMilliseconds(1));
        await client.FlushAsync();

        var items = await Lines(queue);
        var view = Assert.Single(items, IsView);
        Assert.Contains("is_active=true", view);
        Assert.Contains("screen=\"checkout\"", view);
        Assert.True(Number(view, "view_update_time") >= Timestamp(view));
        var action = Assert.Single(items, line => line.StartsWith("action,"));
        Assert.Equal(Tag(view, "view_id"), Tag(action, "view_id"));
        Assert.Equal(Tag(view, "view_id")[..16], Tag(view, "sdk_data_id"));
    }

    [Fact]
    public async Task ActiveView_UpdatesOnSchedulerWithCumulativeCountsAndOneFinalState()
    {
        var queue = new MemoryRumQueue();
        await using var client = CreateClient(queue);
        client.StartView("LongStay");
        var initial = Assert.Single(await Lines(queue), IsView);
        client.AddAction("Save", "custom", TimeSpan.Zero);
        client.AddError("synthetic-stack", "synthetic-error", "test");
        var resource = client.StartResource("https://offline.invalid/resource", "GET");
        client.StopResource(resource, 200);
        for (var index = 0; index < 20; index++) await client.FlushAsync();
        Assert.Single(await Lines(queue), IsView);

        // Real scheduler coverage: no further application activity or explicit Flush.
        var deadline = Stopwatch.StartNew();
        while ((await Lines(queue)).Count(IsView) < 2 && deadline.Elapsed < TimeSpan.FromSeconds(14))
            await Task.Delay(50);
        var update = (await Lines(queue)).Where(IsView).Last();
        Assert.NotEqual(initial, update);
        Assert.Contains("is_active=true", update);
        Assert.Equal(1, Number(update, "view_action_count"));
        Assert.Equal(1, Number(update, "view_error_count"));
        Assert.Equal(1, Number(update, "view_resource_count"));

        client.AddAction("SaveAgain", "custom", TimeSpan.Zero);
        client.StopView(new Dictionary<string, object?> { ["is_active"] = true });
        client.StopView();
        for (var index = 0; index < 20; index++) await client.FlushAsync();
        await Task.Delay(TimeSpan.FromSeconds(11)); // A later scheduler tick must not revive a closed View.
        var views = (await Lines(queue)).Where(IsView).ToArray();
        Assert.Equal(3, views.Length);
        Assert.Contains("is_active=false", views[^1]);
        Assert.Equal(2, Number(views[^1], "view_action_count"));
        AssertLifecycleIdentity(views);
    }

    [Fact]
    public async Task SwitchAndSessionRotation_KeepViewIdentityAndOriginalSession()
    {
        var queue = new MemoryRumQueue();
        await using var client = CreateClient(queue);
        client.StartView("First");
        var initial = Assert.Single(await Lines(queue), IsView);
        var session = typeof(GuanceClient).GetField("session", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(client)!;
        session.GetType().GetField("lastActivity", BindingFlags.Instance | BindingFlags.NonPublic)!
            .SetValue(session, Stopwatch.GetTimestamp() - 16L * 60 * Stopwatch.Frequency);
        client.StartView("Second");
        client.StopView();
        await client.FlushAsync();
        var views = (await Lines(queue)).Where(IsView).ToArray();
        Assert.Equal(4, views.Length);
        AssertLifecycleIdentity(views[..2]);
        AssertLifecycleIdentity(views[2..]);
        Assert.NotEqual(Tag(initial, "session_id"), Tag(views[2], "session_id"));
        Assert.Equal("First", Tag(views[2], "view_referrer"));
    }

    [Theory]
    [InlineData(true)]
    [InlineData(false)]
    public async Task ViewSampling_IsStableForEntireLifecycle(bool sampled)
    {
        var queue = new MemoryRumQueue();
        await using var client = CreateClient(queue, sampled ? 1 : 0);
        client.StartView("Sampling");
        var sampling = typeof(GuanceClient).GetField("sampling", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(client)!;
        sampling.GetType().GetField("<SessionSampled>k__BackingField", BindingFlags.Instance | BindingFlags.NonPublic)!
            .SetValue(sampling, !sampled);
        client.StopView();
        await client.FlushAsync();
        Assert.Equal(sampled ? 2 : 0, (await Lines(queue)).Count(IsView));
    }

    [Fact]
    public async Task ActiveView_IsRecoverableFromDiskBeforeStop()
    {
        var config = Config();
        var queue = new BatchFileRumQueue(config);
        await using var client = new GuanceClient(config, queue, new RetryTransport());
        client.StartView("BeforeAbruptExit");
        client.AddError("synthetic-stack", "synthetic-error", "test");
        await client.FlushAsync();
        // No StopView/Dispose: recover the durable batch while the View is still active.
        await using var recovered = new BatchFileRumQueue(config);
        var batch = await recovered.AcquireAsync(CancellationToken.None);
        Assert.NotNull(batch);
        var view = Assert.Single(batch.Items, item => IsView(item.Line)).Line;
        var error = Assert.Single(batch.Items, item => item.Line.StartsWith("error,")).Line;
        Assert.Contains("is_active=true", view);
        Assert.Equal(Tag(view, "view_id"), Tag(error, "view_id"));
        await recovered.AbandonAsync(batch.LeaseId, CancellationToken.None);
    }

    private static GuanceConfig Config(double sampleRate = 1) => new()
    {
        DatakitUrl = "http://127.0.0.1:1", RumAppId = "view-lifecycle-tests",
        CacheDirectory = Path.Combine(Path.GetTempPath(), "guance-view-tests", Guid.NewGuid().ToString("N")),
        FlushInterval = TimeSpan.FromHours(1), SampleRate = sampleRate,
        Logging = new LogConfig { EnableCustomLog = false }
    };

    private static GuanceClient CreateClient(IRumQueue queue, double sampleRate = 1) =>
        new(Config(sampleRate), queue, new RetryTransport());
    private static async Task<string[]> Lines(MemoryRumQueue queue) =>
        (await queue.PeekAsync(1000, CancellationToken.None)).Select(item => item.Line).ToArray();
    private static bool IsView(string line) => line.StartsWith("view,", StringComparison.Ordinal);
    private static string Tag(string line, string key) => Regex.Match(line, $@"(?:^|,){key}=([^,\s]+)").Groups[1].Value;
    private static long Number(string line, string key) => long.Parse(Regex.Match(line, $@"(?: |,){key}=(\d+)i").Groups[1].Value);
    private static long Timestamp(string line) => long.Parse(line.Trim().Split(' ')[^1]);
    private static void AssertLifecycleIdentity(string[] views)
    {
        foreach (var key in new[] { "view_id", "sdk_data_id", "session_id" })
            Assert.Single(views.Select(line => Tag(line, key)).Distinct());
        Assert.Single(views.Select(Timestamp).Distinct());
        for (var index = 1; index < views.Length; index++)
        {
            Assert.True(Number(views[index], "view_update_time") > Number(views[index - 1], "view_update_time"));
            Assert.True(Number(views[index], "time_spent") >= Number(views[index - 1], "time_spent"));
        }
    }

    private sealed class RetryTransport : IDatawayTransport
    {
        public Task<SendResult> SendAsync(IReadOnlyList<QueuedRumEvent> events, CancellationToken cancellationToken) =>
            Task.FromResult(SendResult.Retry(503, "offline test intake"));
        public void Dispose() { }
    }
}
