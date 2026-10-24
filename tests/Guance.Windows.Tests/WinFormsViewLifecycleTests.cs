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
        using var timer = new Forms.Timer { Interval = 250 };
        Exception? failure = null;
        string? firstId = null;
        string? secondId = null;
        var stage = 0;
        // Exactly the sample's order: enable collection before the first Form is shown.
        client.EnableAutomaticInstrumentation(new AutomaticInstrumentationOptions
        {
            EnableWinForms = true, EnableWpf = false, EnableWinUI = false, EnableWebView = false,
            EnableAppLaunch = false, EnableHttpClient = false, EnableUiThreadBlock = false, EnableUnhandledException = false
        });
        timer.Tick += (_, _) =>
        {
            try
            {
                if (stage == 0)
                {
                    Assert.True(client.GetDiagnosticsSnapshot().HasActiveView,
                        $"First Idle failed to create the main window View. Visible={first.Visible}, active={Forms.Form.ActiveForm?.Name}, focused={first.ContainsFocus}");
                    firstId = client.GetActiveViewCorrelation().Id;
                    Assert.Equal("FirstWindow", client.GetActiveViewCorrelation().Name);
                    first.RaiseActivation();
                    first.RaiseActivation();
                    Assert.Equal(firstId, client.GetActiveViewCorrelation().Id);
                    second.Show();
                    second.Activate();
                }
                else if (stage == 1)
                {
                    secondId = client.GetActiveViewCorrelation().Id;
                    Assert.NotEqual(firstId, secondId);
                    Assert.Equal("SecondWindow", client.GetActiveViewCorrelation().Name);
                    second.RaiseActivation();
                    Assert.Equal(secondId, client.GetActiveViewCorrelation().Id);
                    inactive.Show();
                }
                else if (stage == 2)
                {
                    Assert.Equal(secondId, client.GetActiveViewCorrelation().Id);
                    inactive.Close();
                    Assert.Equal(secondId, client.GetActiveViewCorrelation().Id);
                    first.Activate();
                }
                else if (stage == 3)
                {
                    var returnedId = client.GetActiveViewCorrelation().Id;
                    Assert.NotEqual(firstId, returnedId);
                    Assert.Equal("FirstWindow", client.GetActiveViewCorrelation().Name);
                    second.Close();
                    Assert.Equal(returnedId, client.GetActiveViewCorrelation().Id);
                    first.RaiseActivation();
                    Assert.Equal(returnedId, client.GetActiveViewCorrelation().Id);
                    first.Close();
                    Assert.False(client.GetDiagnosticsSnapshot().HasActiveView);
                    timer.Stop();
                }
                stage++;
            }
            catch (Exception ex)
            {
                failure = ex;
                timer.Stop();
                first.Close();
            }
        };
        first.Shown += (_, _) => timer.Start();
        try
        {
            Forms.Application.Run(first);
            if (failure is not null) throw failure;
            Assert.Equal(4, stage);
            client.FlushAsync().GetAwaiter().GetResult();
            var views = queue.PeekAsync(100, CancellationToken.None).GetAwaiter().GetResult()
                .Where(item => item.Line.StartsWith("view,")).ToArray();
            Assert.Equal(6, views.Length); // Three page visits, each with one initial and one terminal record.
            Assert.Equal(3, views.Count(item => item.Line.Contains("is_active=true")));
            Assert.Equal(3, views.Count(item => item.Line.Contains("is_active=false")));
            Assert.DoesNotContain(views, item => item.Line.Contains("view_name=InactiveWindow"));
        }
        finally { client.DisposeAsync().AsTask().GetAwaiter().GetResult(); }
    }

    private sealed class TestForm : Forms.Form
    {
        public bool ActivateOnShow { get; set; } = true;
        protected override bool ShowWithoutActivation => !ActivateOnShow;
        public TestForm()
        {
            ShowInTaskbar = false;
            StartPosition = Forms.FormStartPosition.Manual;
            Location = new System.Drawing.Point(-30000, -30000);
        }
        public void RaiseActivation() => OnActivated(EventArgs.Empty);
    }

    private sealed class RetryTransport : IDatawayTransport
    {
        public Task<SendResult> SendAsync(IReadOnlyList<QueuedRumEvent> events, CancellationToken cancellationToken) =>
            Task.FromResult(SendResult.Retry(503, "offline test intake"));
        public void Dispose() { }
    }
}
#endif
