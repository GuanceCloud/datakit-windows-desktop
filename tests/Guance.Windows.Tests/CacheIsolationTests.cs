using System.IO;
using Guance.Windows.Queue;
using Xunit;

namespace Guance.Windows.Tests;

public sealed class CacheIsolationTests
{
    private static GuanceConfig Config(string? root, string app = "app-a", string intake = "http://127.0.0.1:1", string? token = null) => new()
    {
        CacheDirectory = root, RumAppId = app,
        DatakitUrl = token is null ? intake : null,
        DatawayUrl = token is null ? null : intake, ClientToken = token,
        Cache = new CacheOptions { MaxBatchItems = 1 }
    };

    [Theory]
    [InlineData(null)]
    [InlineData("explicit")]
    public void ScopeSeparatesApplicationDestinationAndCredential(string? directory)
    {
        var root = directory is null ? null : Path.Combine(Path.GetTempPath(), "guance-scope", Guid.NewGuid().ToString("N"));
        var path = CachePath.GetRoot(Config(root));
        Assert.Equal(path, CachePath.GetRoot(Config(root)));
        Assert.NotEqual(path, CachePath.GetRoot(Config(root, app: "app-b")));
        Assert.NotEqual(path, CachePath.GetRoot(Config(root, intake: "http://127.0.0.1:2")));
        var authenticated = CachePath.GetRoot(Config(root, token: "synthetic-secret-a"));
        Assert.NotEqual(authenticated, CachePath.GetRoot(Config(root, token: "synthetic-secret-b")));
        Assert.DoesNotContain("synthetic-secret", authenticated);
    }

    [Fact]
    public async Task SharedExplicitParentCannotReadAnotherApplicationsBatch()
    {
        var root = Path.Combine(Path.GetTempPath(), "guance-scope", Guid.NewGuid().ToString("N"));
        await using var first = new BatchFileRumQueue(Config(root));
        await first.EnqueueAsync("app-a\n", CancellationToken.None);
        await using var other = new BatchFileRumQueue(Config(root, app: "app-b"));
        Assert.Null(await other.AcquireAsync(CancellationToken.None));
        Assert.NotNull(await first.AcquireAsync(CancellationToken.None));
    }

    [Fact]
    public async Task CopiedForeignBatchIsNotDelivered()
    {
        var root = Path.Combine(Path.GetTempPath(), "guance-scope", Guid.NewGuid().ToString("N"));
        var a = Config(root);
        var b = Config(root, intake: "http://127.0.0.1:2");
        await using var first = new BatchFileRumQueue(a);
        await using var other = new BatchFileRumQueue(b);
        await first.EnqueueAsync("private-a\n", CancellationToken.None);
        var source = Directory.GetFiles(Path.Combine(CachePath.GetRoot(a), "v1", "rum", "ready"), "*.batch").Single();
        var target = Path.Combine(CachePath.GetRoot(b), "v1", "rum", "ready", "copied.batch");
        File.Copy(source, target);
        Assert.Null(await other.AcquireAsync(CancellationToken.None));
    }

    [Fact]
    public async Task UnscopedLegacyFilesAreRetainedAndNeverAdopted()
    {
        var root = Path.Combine(Path.GetTempPath(), "guance-legacy", Guid.NewGuid().ToString("N"));
        var config = Config(root);
        var old = Path.Combine(root, "v1", "rum", "ready", "legacy.batch");
        Directory.CreateDirectory(Path.GetDirectoryName(old)!);
        var data = System.Text.Encoding.UTF8.GetBytes("unknown-old-owner");
        File.WriteAllBytes(old, data);
        await using var queue = new BatchFileRumQueue(config);
        Assert.Null(await queue.AcquireAsync(CancellationToken.None));
        Assert.Equal(data, File.ReadAllBytes(old));
        await queue.EnqueueAsync("new-owned\n", CancellationToken.None);
        Assert.NotNull(await queue.AcquireAsync(CancellationToken.None));
    }

    [Theory]
    [InlineData(1)]
    [InlineData(2)]
    [InlineData(3)]
    public async Task EveryStreamSeparatesIntakes(int stream)
    {
        var root = Path.Combine(Path.GetTempPath(), "guance-stream-scope", Guid.NewGuid().ToString("N"));
        var kind = (BatchStreamKind)stream;
        var lines = kind != BatchStreamKind.SessionReplay;
        await using var a = new BatchFileStore(Config(root), kind, "text/plain", lines, CacheAdmissionPolicy.DiscardOldest);
        await using var b = new BatchFileStore(Config(root, intake: "http://127.0.0.1:2"), kind, "text/plain", lines, CacheAdmissionPolicy.DiscardOldest);
        if (lines) await a.AppendLineAsync("private-stream-a", CancellationToken.None);
        else await a.WriteBatchAsync("text/plain", new byte[] { 1, 2, 3 }, 1, CancellationToken.None);
        Assert.Null(await b.AcquireAsync(CancellationToken.None));
        Assert.NotNull(await a.AcquireAsync(CancellationToken.None));
    }

    [Fact]
    public async Task OldHeaderInNewNamespaceIsQuarantinedWithoutUpload()
    {
        var root = Path.Combine(Path.GetTempPath(), "guance-old-header", Guid.NewGuid().ToString("N"));
        var config = Config(root);
        await using var queue = new BatchFileRumQueue(config);
        await queue.EnqueueAsync("old-format\n", CancellationToken.None);
        var path = Directory.GetFiles(Path.Combine(CachePath.GetRoot(config), "v1", "rum", "ready"), "*.batch").Single();
        var data = File.ReadAllBytes(path);
        System.Buffers.Binary.BinaryPrimitives.WriteInt32LittleEndian(data.AsSpan(8, 4), 1);
        File.WriteAllBytes(path, data);
        Assert.Null(await queue.AcquireAsync(CancellationToken.None));
        var quarantined = Directory.GetFiles(Path.Combine(CachePath.GetRoot(config), "v1", "rum", "quarantine"), "*.unowned").Single();
        Assert.Equal(data, File.ReadAllBytes(quarantined));
    }
}
