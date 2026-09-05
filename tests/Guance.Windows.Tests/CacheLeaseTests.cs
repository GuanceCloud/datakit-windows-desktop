using System.IO;
using System.Diagnostics;
using Guance.Windows.Queue;
using Xunit;

namespace Guance.Windows.Tests;

public sealed class CacheLeaseTests
{
    [Theory]
    [InlineData(false)]
    [InlineData(true)]
    public async Task RunningPeerRecoversAfterOwnerProcessExits(bool crash)
    {
        var root = Path.Combine(Path.GetTempPath(), "guance-process-lease", Guid.NewGuid().ToString("N"));
        var config = new GuanceConfig
        {
            CacheDirectory = root, RumAppId = "process-app", DatakitUrl = "http://127.0.0.1:1",
            Cache = new CacheOptions { MaxBatchItems = 1 }
        };
        var directory = new DirectoryInfo(AppContext.BaseDirectory);
        while (directory is not null && !Directory.Exists(Path.Combine(directory.FullName, "tests", "Guance.Windows.QueueProcess")))
            directory = directory.Parent;
        Assert.NotNull(directory);
#if DEBUG
        const string build = "Debug";
#else
        const string build = "Release";
#endif
        var dll = Path.Combine(directory.FullName, "tests", "Guance.Windows.QueueProcess", "bin", build, "net8.0", "Guance.Windows.QueueProcess.dll");
        var start = new ProcessStartInfo("dotnet")
        {
            UseShellExecute = false, CreateNoWindow = true,
            RedirectStandardOutput = true, RedirectStandardError = true, RedirectStandardInput = true
        };
        start.ArgumentList.Add(dll);
        start.ArgumentList.Add(root);
        using var child = Process.Start(start)!;
        try
        {
            var lease = await child.StandardOutput.ReadLineAsync().WaitAsync(TimeSpan.FromSeconds(15));
            Assert.NotNull(lease);
            await using var peer = new BatchFileRumQueue(config);
            Assert.Null(await peer.AcquireAsync(CancellationToken.None));
            await peer.CompleteAsync(lease, CancellationToken.None);
            await peer.AbandonAsync(lease, CancellationToken.None);
            Assert.True(File.Exists(lease));
            if (crash) child.Kill();
            else await child.StandardInput.WriteLineAsync("release");
            await child.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(10));
            QueueBatch<QueuedRumEvent>? recovered = null;
            var until = Stopwatch.StartNew();
            while (recovered is null && until.Elapsed < TimeSpan.FromSeconds(3))
            {
                recovered = await peer.AcquireAsync(CancellationToken.None);
                if (recovered is null) await Task.Delay(20);
            }
            Assert.NotNull(recovered);
            Assert.Equal("child-owned\n", Assert.Single(recovered.Items).Line);
            Assert.NotEqual(lease, recovered.LeaseId);
            await peer.CompleteAsync(recovered.LeaseId, CancellationToken.None);
            Assert.Null(await peer.AcquireAsync(CancellationToken.None));
        }
        finally
        {
            if (!child.HasExited) { child.Kill(); await child.WaitForExitAsync(); }
        }
    }

    [Fact]
    public async Task LiveInstanceRetainsLeaseAndStaleCompletionCannotDeleteRetry()
    {
        var config = new GuanceConfig
        {
            CacheDirectory = Path.Combine(Path.GetTempPath(), "guance-lease", Guid.NewGuid().ToString("N")),
            Cache = new CacheOptions { MaxBatchItems = 1 }
        };
        await using var a = new BatchFileRumQueue(config);
        await a.EnqueueAsync("held\n", CancellationToken.None);
        var first = (await a.AcquireAsync(CancellationToken.None))!;
        File.SetLastWriteTimeUtc(first.LeaseId, DateTime.UtcNow.AddDays(-30));
        await using var b = new BatchFileRumQueue(config);
        Assert.Null(await b.AcquireAsync(CancellationToken.None));
        Assert.True(File.Exists(first.LeaseId));
        File.SetLastWriteTimeUtc(first.LeaseId, DateTime.UtcNow);
        await a.AbandonAsync(first.LeaseId, CancellationToken.None);
        var retry = (await a.AcquireAsync(CancellationToken.None))!;
        Assert.NotEqual(first.LeaseId, retry.LeaseId);
        await a.CompleteAsync(first.LeaseId, CancellationToken.None);
        Assert.True(File.Exists(retry.LeaseId));
        await b.CompleteAsync(retry.LeaseId, CancellationToken.None);
        Assert.True(File.Exists(retry.LeaseId));
        await a.AbandonAsync(retry.LeaseId, CancellationToken.None);
        Assert.NotNull(await b.AcquireAsync(CancellationToken.None));
    }
}
