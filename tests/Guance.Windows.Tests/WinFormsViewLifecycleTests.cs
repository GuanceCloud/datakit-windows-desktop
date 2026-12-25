#if WINDOWS
using System.IO;
using Guance.Windows.Queue;
using Guance.Windows.Transport;
using Forms = System.Windows.Forms;
using Xunit;

namespace Guance.Windows.Tests;

[Collection(WpfUiTestCollection.Name)]
[Trait("Execution", "DesktopUiRuntime")]
public sealed class WinFormsViewLifecycleTests
{
    [Fact]
    public async Task BeforeApplicationRun_CapturesFirstViewAndKeepsWindowOwnership()
    {
        var completion = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var thread = new Thread(() =>
        {
            try
            {
                RunMessageLoopScenario();
                completion.SetResult();
            }
            catch (Exception ex) { completion.SetException(ex); }
        }) { IsBackground = true };
        thread.SetApartmentState(ApartmentState.STA);
        thread.Start();
        await completion.Task.WaitAsync(TimeSpan.FromSeconds(20));
    }

    private static void RunMessageLoopScenario()
    {
        var queue = new MemoryRumQueue();
        var client = new GuanceClient(new GuanceConfig
        {
            DatakitUrl = "http://127.0.0.1:1", RumAppId = "winforms-view-tests",
            CacheDirectory = Path.Combine(Path.GetTempPath(), "guance-winforms-view", Guid.NewGuid().ToString("N")),
            Logging = new LogConfig { EnableCustomLog = false }, FlushInterval = TimeSpan.FromHours(1)
        }, queue, new RetryTransport());
        using var first = new TestForm { Name = "FirstWindow", Text = "FirstWindow" };
        using var second = new TestForm { Name = "SecondWindow", Text = "SecondWindow" };
        using var inactive = new TestForm { Name = "InactiveWindow", Text = "InactiveWindow", ActivateOnShow = false };

        // Exactly the sample's order: enable collection before the first Form is shown.
        client.EnableAutomaticInstrumentation(new AutomaticInstrumentationOptions
        {
            EnableWinForms = true, EnableWpf = false, EnableWinUI = false, EnableWebView = false,
            EnableAppLaunch = false, EnableHttpClient = false, EnableUiThreadBlock = false, EnableUnhandledException = false
        });

        async Task ExerciseWindowsAsync()
        {
            try
            {
                await NextIdleAsync();
                first.AssertActive();
                Assert.True(client.GetDiagnosticsSnapshot().HasActiveView);
                var firstId = client.GetActiveViewCorrelation().Id;
                Assert.Equal("FirstWindow", client.GetActiveViewCorrelation().Name);
                first.Reactivate();
                first.Reactivate();
                Assert.Equal(firstId, client.GetActiveViewCorrelation().Id);

                second.Show();
                await NextIdleAsync();
                second.AssertActive();
                var secondId = client.GetActiveViewCorrelation().Id;
                Assert.NotEqual(firstId, secondId);
                Assert.Equal("SecondWindow", client.GetActiveViewCorrelation().Name);
                second.Reactivate();
                Assert.Equal(secondId, client.GetActiveViewCorrelation().Id);

                inactive.Show();
                await NextIdleAsync();
                Assert.Equal(0, inactive.Activations);
                Assert.False(inactive.ContainsFocus);
                second.AssertActive();
                Assert.Equal(secondId, client.GetActiveViewCorrelation().Id);
                inactive.Close();
                Assert.Equal(secondId, client.GetActiveViewCorrelation().Id);

                first.SelectAndVerifyActivation();
                await NextIdleAsync();
                first.AssertActive();
                var returnedId = client.GetActiveViewCorrelation().Id;
                Assert.NotEqual(firstId, returnedId);
                Assert.NotEqual(secondId, returnedId);
                Assert.Equal("FirstWindow", client.GetActiveViewCorrelation().Name);
                second.Close();
                Assert.Equal(returnedId, client.GetActiveViewCorrelation().Id);
                first.Reactivate();
                Assert.Equal(returnedId, client.GetActiveViewCorrelation().Id);
            }
            finally
            {
                first.Close();
            }
            Assert.False(client.GetDiagnosticsSnapshot().HasActiveView);
        }

        Task? scenario = null;
        first.Shown += (_, _) => scenario = ExerciseWindowsAsync();
        try
        {
            Forms.Application.Run(first);
            Assert.NotNull(scenario);
            Assert.True(scenario.IsCompleted, "The message loop exited before the window scenario completed.");
            scenario.GetAwaiter().GetResult();
            client.FlushAsync().GetAwaiter().GetResult();
            var views = queue.PeekAsync(100, CancellationToken.None).GetAwaiter().GetResult()
                .Where(item => item.Line.StartsWith("view,")).ToArray();
            Assert.Equal(6, views.Length); // Three page visits, each with one initial and one terminal record.
            Assert.Equal(3, views.Count(item => item.Line.Contains("is_active=true")));
            Assert.Equal(3, views.Count(item => item.Line.Contains("is_active=false")));
            Assert.DoesNotContain(views, item => item.Line.Contains("view_name=InactiveWindow"));
            Assert.DoesNotContain(views, item => item.Line.Contains("view_name=Transient"));
        }
        finally { client.DisposeAsync().AsTask().GetAwaiter().GetResult(); }
    }

    // The SDK discovers open forms on Application.Idle. Wait for that actual message-loop boundary.
    private static async Task NextIdleAsync()
    {
        var idle = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        void OnIdle(object? sender, EventArgs args) => idle.TrySetResult();
        Forms.Application.Idle += OnIdle;
        try { await idle.Task.WaitAsync(TimeSpan.FromSeconds(4)); }
        finally { Forms.Application.Idle -= OnIdle; }
    }

    private sealed class TestForm : Forms.Form
    {
        public int Activations { get; private set; }
        public bool ActivateOnShow { get; set; } = true;
        protected override bool ShowWithoutActivation => !ActivateOnShow;
        public TestForm()
        {
            ShowInTaskbar = false;
            StartPosition = Forms.FormStartPosition.Manual;
            Location = new System.Drawing.Point(-30000, -30000);
            Activated += (_, _) => Activations++;
        }

        public void AssertActive()
        {
            Assert.True(ContainsFocus, $"{Name} did not receive focus on the UI thread.");
            Assert.True(Activations > 0, $"{Name} did not receive Activated.");
        }

        public void SelectAndVerifyActivation()
        {
            // Select switches windows on this UI thread even when the desktop is disconnected.
            var previous = Activations;
            Select();
            AssertActive();
            Assert.True(Activations > previous, $"{Name} did not receive a new Activated event.");
        }

        public void Reactivate()
        {
            // Transfer focus and return before the next Idle, so no other tracked View starts.
            using var transient = new TestForm { Name = "Transient" };
            transient.Show();
            Assert.True(transient.ContainsFocus);
            Assert.False(ContainsFocus);
            SelectAndVerifyActivation();
        }
    }

    private sealed class RetryTransport : IDatawayTransport
    {
        public Task<SendResult> SendAsync(IReadOnlyList<QueuedRumEvent> events, CancellationToken cancellationToken) =>
            Task.FromResult(SendResult.Retry(503, "offline test intake"));
        public void Dispose() { }
    }
}
#endif
