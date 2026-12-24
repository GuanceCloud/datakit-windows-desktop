using System.Runtime.CompilerServices;
using Guance.Windows.Queue;
using Guance.Windows.Transport;
using Xunit;
#if WINDOWS
using Forms = System.Windows.Forms;
#endif

namespace Guance.Windows.Tests;

[Collection(nameof(ShutdownTests))]
public sealed class UiLifetimeTests
{
    [Fact]
    public async Task WinUiLiveElementReleasesDisposedClientAndCanReattach()
    {
        var button = new Microsoft.UI.Xaml.Controls.Button { Name = "Persistent" };
        var window = new Window { Content = button };
        var previous = AttachAndDispose(window);
        AssertCollected(previous);
        Assert.Equal(0, button.ClickSubscriberCount);
        await using var replacement = CreateClient();
        replacement.AttachWinUIWindow(window);
        replacement.AttachWinUIWindow(window);
        Assert.Equal(1, button.ClickSubscriberCount);
        button.RaiseClick();
        Assert.Equal(1, replacement.GetDiagnosticsSnapshot().ActiveActionCount);
        GC.KeepAlive(window);
    }

    [Fact]
    public async Task WinUiClosedWindowStopsReceivingElementEvents()
    {
        await using var client = CreateClient();
        var button = new Microsoft.UI.Xaml.Controls.Button();
        var window = new Window { Content = button };
        client.AttachWinUIWindow(window);
        window.Close();
        button.RaiseClick();
        Assert.Equal(0, client.GetDiagnosticsSnapshot().ActiveActionCount);
        Assert.Equal(0, button.ClickSubscriberCount);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference AttachAndDispose(Window window)
    {
        var client = CreateClient();
        client.AttachWinUIWindow(window);
        client.DisposeAsync().AsTask().GetAwaiter().GetResult();
        return new WeakReference(client);
    }

#if WINDOWS
    [Fact]
    public async Task WinFormsLiveControlsReleaseDisposedClientAndCanReattach()
    {
        var result = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var thread = new Thread(() =>
        {
            try
            {
                using var form = new Forms.Form { ShowInTaskbar = false };
                using var menu = new Forms.MenuStrip();
                var item = new Forms.ToolStripMenuItem("Open");
                menu.Items.Add(item);
                form.MainMenuStrip = menu;
                form.Controls.Add(menu);
                form.Controls.Add(new Forms.Button { Text = "Save" });
                form.Show();
                var previous = AttachFormsAndDispose(item);
                AssertCollected(previous);
                var replacement = CreateClient();
                try
                {
                    EnableForms(replacement);
                    item.PerformClick();
                    Assert.Equal(1, replacement.GetDiagnosticsSnapshot().ActiveActionCount);
                }
                finally
                {
                    replacement.DisposeAsync().AsTask().GetAwaiter().GetResult();
                }
                result.SetResult();
            }
            catch (Exception error) { result.TrySetException(error); }
        });
        thread.SetApartmentState(ApartmentState.STA);
        thread.Start();
        await result.Task.WaitAsync(TimeSpan.FromSeconds(15));
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference AttachFormsAndDispose(Forms.ToolStripItem item)
    {
        var client = CreateClient();
        EnableForms(client);
        item.PerformClick();
        Assert.Equal(1, client.GetDiagnosticsSnapshot().ActiveActionCount);
        client.DisposeAsync().AsTask().GetAwaiter().GetResult();
        return new WeakReference(client);
    }

    private static void EnableForms(GuanceClient client)
    {
        client.EnableAutomaticInstrumentation(new AutomaticInstrumentationOptions
        {
            EnableWpf = false, EnableWinForms = true, EnableAppLaunch = false, EnableUnhandledException = false,
            EnableHttpClient = false, EnableUiThreadBlock = false
        });
        Forms.Application.RaiseIdle(EventArgs.Empty);
    }
#endif

    private static void AssertCollected(WeakReference reference)
    {
        for (var attempt = 0; attempt < 5 && reference.IsAlive; attempt++)
        {
            GC.Collect();
            GC.WaitForPendingFinalizers();
            GC.Collect();
            if (reference.IsAlive) Thread.Sleep(20);
        }
        Assert.False(reference.IsAlive);
    }

    private static GuanceClient CreateClient() => new(
        new GuanceConfig { DatakitUrl = "http://127.0.0.1:1", RumAppId = "lifetime" },
        new MemoryRumQueue(), new HoldTransport());

    private sealed class HoldTransport : IDatawayTransport
    {
        public Task<SendResult> SendAsync(IReadOnlyList<QueuedRumEvent> events, CancellationToken token) =>
            Task.FromResult(SendResult.Retry(500, "retain test events"));
        public void Dispose() { }
    }

    private sealed class Window
    {
        public object? Content { get; init; }
        public event EventHandler? Closed;
        public void Close() => Closed?.Invoke(this, EventArgs.Empty);
    }
}
