using Guance.Windows.Queue;
using Guance.Windows.Transport;
using Xunit;

namespace Guance.Windows.Tests;

[Trait("Execution", "DesktopUiRuntime")]
public sealed class AutomaticActionInstrumentationTests
{
    [Theory]
    [InlineData("TextBox")]
    [InlineData("PasswordBox")]
    [InlineData("ComboBox")]
    public async Task AttachedWinUiInput_DoesNotUseCurrentTextAsActionName(string controlType)
    {
        using var cache = new TemporaryCache();
        var rumQueue = new MemoryRumQueue();
        await using var client = new GuanceClient(
            new GuanceConfig
            {
                DatakitUrl = "http://127.0.0.1:1",
                RumAppId = "synthetic-input-privacy",
                CacheDirectory = cache.Path,
                FlushInterval = TimeSpan.FromHours(1),
                SessionReplay = new RumSessionReplayConfig { Enabled = false }
            }, rumQueue, new HoldRumTransport());
        const string value = "synthetic-private-value";
        Microsoft.UI.Xaml.Controls.TextBox input = controlType switch
        {
            "PasswordBox" => new Microsoft.UI.Xaml.Controls.PasswordBox { Text = value },
            "ComboBox" => new Microsoft.UI.Xaml.Controls.ComboBox { Text = value },
            _ => new Microsoft.UI.Xaml.Controls.TextBox { Text = value }
        };
        client.StartView("Input host");
        client.AttachWinUIWindow(new FakeWinUiWindow { Content = input });
        if (input is Microsoft.UI.Xaml.Controls.ComboBox combo) combo.RaiseSelectionChanged();
        else input.RaiseGotFocus();
        client.StopView();
        var lines = (await rumQueue.PeekAsync(20, CancellationToken.None)).Select(item => item.Line).ToArray();
        Assert.DoesNotContain(lines, line => line.Contains(value, StringComparison.Ordinal));
        Assert.Contains(lines, line => line.StartsWith("action,", StringComparison.Ordinal) &&
            line.Contains("action_name=" + controlType + ",", StringComparison.Ordinal));
    }

    [Fact]
    public async Task AttachedWinUiWindow_ClassifiesKeyboardAndPointerActivations()
    {
        var rumQueue = new MemoryRumQueue();
        await using var client = new GuanceClient(
            new GuanceConfig
            {
                DatakitUrl = "http://127.0.0.1:9529",
                RumAppId = "app",
                FlushInterval = TimeSpan.FromHours(1)
            },
            rumQueue,
            new HoldRumTransport());
        var button = new Microsoft.UI.Xaml.Controls.Button { Name = "WinUiActionButton" };
        var window = new FakeWinUiWindow { Content = button };

        client.StartView("WinUI host");
        client.AttachWinUIWindow(window);

        button.RaiseKeyDown();
        button.RaiseClick();
        button.RaiseKeyUp();
        await Task.Delay(120);
        button.RaisePointerPressed();
        button.RaiseClick();
        client.StopView();

        var lines = (await rumQueue.PeekAsync(20, CancellationToken.None))
            .Select(item => item.Line)
            .Where(line => line.StartsWith("action,", StringComparison.Ordinal))
            .ToArray();

        Assert.Contains(lines, line =>
            line.Contains("action_name=WinUiActionButton", StringComparison.Ordinal) &&
            line.Contains("action_type=key", StringComparison.Ordinal));
        Assert.Contains(lines, line =>
            line.Contains("action_name=WinUiActionButton", StringComparison.Ordinal) &&
            line.Contains("action_type=click", StringComparison.Ordinal));
        Assert.All(
            lines,
            line => Assert.True(
                line.Contains(",action_type=click,", StringComparison.Ordinal) ||
                line.Contains(",action_type=key,", StringComparison.Ordinal),
                $"Unexpected automatic WinUI action type: {line}"));
    }

    private sealed class FakeWinUiWindow
    {
        public object? Content { get; init; }
    }

    private sealed class TemporaryCache : IDisposable
    {
        public string Path { get; } = System.IO.Path.Combine(System.IO.Path.GetTempPath(), "guance-winui-privacy-" + Guid.NewGuid());

        public void Dispose()
        {
            if (System.IO.Directory.Exists(Path)) System.IO.Directory.Delete(Path, recursive: true);
        }
    }

    private sealed class HoldRumTransport : IDatawayTransport
    {
        public Task<SendResult> SendAsync(IReadOnlyList<QueuedRumEvent> events, CancellationToken cancellationToken) =>
            Task.FromResult(SendResult.Retry(500, "hold queue for assertions"));

        public void Dispose()
        {
        }
    }
}
