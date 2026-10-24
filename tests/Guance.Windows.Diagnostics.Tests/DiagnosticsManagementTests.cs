using System.Text.Json.Nodes;
using Guance.Windows.Diagnostics;
using Xunit;

[assembly: CollectionBehavior(DisableTestParallelization = true)]

namespace Guance.Windows.Diagnostics.Tests;

public sealed class DiagnosticsManagementTests
{
    [Fact]
    public void DirectoryOwnershipIsExclusiveAndDisposeReleasesIt()
    {
        using var files = new DiagnosticFiles();
        using (var first = new WindowsDiagnostics(files.Root))
        {
            Assert.ThrowsAny<IOException>(() => new WindowsDiagnostics(files.Root));
            Assert.Equal("idle", first.Status()["state"]!.GetValue<string>());
        }

        using var reopened = new WindowsDiagnostics(files.Root);
        Assert.Equal("idle", reopened.Status()["state"]!.GetValue<string>());
        Assert.Empty(reopened.Sessions());
    }

    [Fact]
    public void ASecondCollectorCannotTakeOverAnActiveProcessObserver()
    {
        using var files = new DiagnosticFiles();
        using var otherFiles = new DiagnosticFiles();
        using var first = new WindowsDiagnostics(files.Root);
        using var second = new WindowsDiagnostics(otherFiles.Root);
        var firstId = first.Start();

        Assert.Throws<InvalidOperationException>(() => second.Start());
        Assert.Equal(firstId, first.Status()["session_id"]!.GetValue<string>());
        Assert.Empty(second.Sessions());

        first.Stop();
        second.Start();
        Assert.Equal("active", second.Status()["state"]!.GetValue<string>());
        second.Stop();
    }

    [Fact]
    public void ExportCreatesCallerOwnedCopyAndDeleteOnlyRemovesSource()
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root);
        var id = diagnostics.Start();
        var export = Path.Combine(files.Parent, "export");

        Assert.Throws<InvalidOperationException>(() => diagnostics.ExportSession(id, export));
        Assert.Throws<InvalidOperationException>(() => diagnostics.DeleteSession(id));
        Assert.False(Directory.Exists(export));

        var stopped = diagnostics.Stop();
        diagnostics.ExportSession(id, export);
        Assert.True(File.Exists(Path.Combine(export, "summary.json")));
        Assert.True(File.Exists(Path.Combine(export, "events.jsonl")));
        var exported = JsonNode.Parse(File.ReadAllText(Path.Combine(export, "summary.json")))!;
        Assert.Equal(stopped["session_id"]!.GetValue<string>(), exported["session_id"]!.GetValue<string>());
        Assert.Equal("stopped", exported["state"]!.GetValue<string>());
        Assert.ThrowsAny<IOException>(() => diagnostics.ExportSession(id, export));

        diagnostics.DeleteSession(id);
        Assert.Empty(diagnostics.Sessions());
        Assert.True(File.Exists(Path.Combine(export, "summary.json")));
        Assert.False(Directory.Exists(Path.Combine(files.Root, id)));
    }

    [Fact]
    public void ManagementRejectsTraversalAndExportsInsideDiagnosticsStorage()
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root);
        var id = diagnostics.Start();
        diagnostics.Stop();

        Assert.ThrowsAny<ArgumentException>(() => diagnostics.Summary("../outside"));
        Assert.ThrowsAny<ArgumentException>(() => diagnostics.Records(Path.GetFullPath(files.Parent)));
        Assert.ThrowsAny<ArgumentException>(() => diagnostics.DeleteSession("..\\outside"));
        Assert.ThrowsAny<IOException>(() => diagnostics.ExportSession(id, Path.Combine(files.Root, "export")));
        Assert.ThrowsAny<IOException>(() => diagnostics.ExportSession(id, files.Root));
        Assert.ThrowsAny<IOException>(() => diagnostics.ExportSession(id, files.Parent));
        Assert.ThrowsAny<ArgumentException>(() => diagnostics.Records(id, -1));
        Assert.ThrowsAny<ArgumentException>(() => diagnostics.Records(id, 0, 0));
        Assert.ThrowsAny<ArgumentException>(() => diagnostics.Records(id, 0, 1001));
        Assert.Single(diagnostics.Sessions());
    }

    [Theory]
    [InlineData(true)]
    [InlineData(false)]
    public void ReopeningRecoversUnfinishedOrMalformedCheckpointWithoutStartingCollection(bool readable)
    {
        using var files = new DiagnosticFiles();
        var id = Guid.NewGuid().ToString();
        var directory = Directory.CreateDirectory(Path.Combine(files.Root, id)).FullName;
        var checkpoint = readable
            ? new JsonObject
            {
                ["schema_version"] = 1,
                ["session_id"] = id,
                ["state"] = "active",
                ["updated_ms"] = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds(),
                ["counters"] = new JsonObject { ["rum.upload_start.observations"] = 3 }
            }.ToJsonString()
            : "{\"session_id\":";
        File.WriteAllText(Path.Combine(directory, "summary.json"), checkpoint);
        File.WriteAllText(Path.Combine(directory, "events.jsonl"), "{\"event_type\":\"upload_start\"}\n{\"incomplete\":");

        using var diagnostics = new WindowsDiagnostics(files.Root);
        Assert.Equal("idle", diagnostics.Status()["state"]!.GetValue<string>());
        var recovered = diagnostics.Summary(id);
        Assert.Equal("interrupted", recovered["state"]!.GetValue<string>());
        Assert.True(recovered["incomplete"]!.GetValue<bool>());
        Assert.Single(diagnostics.Records(id));
        if (readable)
            Assert.Equal(3, recovered["counters"]!["rum.upload_start.observations"]!.GetValue<int>());
        else
            Assert.NotNull(recovered["last_error"]);
    }

    [Fact]
    public void CleanupRemovesExpiredSessionsWithoutTouchingUnrelatedDirectories()
    {
        using var files = new DiagnosticFiles();
        var expired = Guid.NewGuid().ToString();
        var expiredDirectory = Directory.CreateDirectory(Path.Combine(files.Root, expired)).FullName;
        File.WriteAllText(Path.Combine(expiredDirectory, "summary.json"), new JsonObject
        {
            ["schema_version"] = 1,
            ["session_id"] = expired,
            ["state"] = "stopped",
            ["updated_ms"] = DateTimeOffset.UtcNow.AddDays(-8).ToUnixTimeMilliseconds()
        }.ToJsonString());
        var unrelated = Directory.CreateDirectory(Path.Combine(files.Root, "caller-owned")).FullName;
        File.WriteAllText(Path.Combine(unrelated, "keep.txt"), "keep");

        using var diagnostics = new WindowsDiagnostics(files.Root);
        diagnostics.Cleanup();

        Assert.False(Directory.Exists(expiredDirectory));
        Assert.True(File.Exists(Path.Combine(unrelated, "keep.txt")));
    }

    [Fact]
    public void StartingReservesItsMaximumSizeAndPrunesAnOlderEndedSession()
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root, new DiagnosticsOptions
        {
            SessionBytes = 160 * 1024,
            TotalBytes = 160 * 1024
        });
        var old = diagnostics.Start();
        diagnostics.Stop();
        var exported = Path.Combine(files.Parent, "old-export");
        diagnostics.ExportSession(old, exported);

        var current = diagnostics.Start();
        diagnostics.Cleanup();

        Assert.NotEqual(old, current);
        Assert.False(Directory.Exists(Path.Combine(files.Root, old)));
        Assert.True(Directory.Exists(Path.Combine(files.Root, current)));
        Assert.True(File.Exists(Path.Combine(exported, "summary.json")));
        Assert.Equal(current, Assert.Single(diagnostics.Sessions())["session_id"]!.GetValue<string>());
        diagnostics.Stop();
    }

    [Theory]
    [InlineData(131071, 1048576, 1024, 7)]
    [InlineData(1048576, 131072, 1024, 7)]
    [InlineData(131072, 1048576, 0, 7)]
    [InlineData(131072, 1048576, 65537, 7)]
    [InlineData(131072, 1048576, 1024, 0)]
    public void InvalidLimitsAreRejectedBeforeTakingDirectoryOwnership(long session, long total, int queue, int days)
    {
        using var files = new DiagnosticFiles();
        Assert.Throws<ArgumentOutOfRangeException>(() => new WindowsDiagnostics(files.Root, new DiagnosticsOptions
        {
            SessionBytes = session,
            TotalBytes = total,
            QueueCapacity = queue,
            Retention = TimeSpan.FromDays(days)
        }));
        using var valid = new WindowsDiagnostics(files.Root);
        Assert.Empty(valid.Sessions());
    }

    [Fact]
    public void VolumeRootCannotBeUsedAsDiagnosticStorage()
    {
        var root = Path.GetPathRoot(Path.GetFullPath(Path.GetTempPath()))!;
        Assert.ThrowsAny<ArgumentException>(() => new WindowsDiagnostics(root));
    }

    [Theory]
    [InlineData("1.5", "123")]
    [InlineData("99999999999999999999999999", "123")]
    [InlineData("1", "1.5")]
    public void CorruptedNumericCheckpointFieldsDoNotBlockRecovery(string version, string updated)
    {
        using var files = new DiagnosticFiles();
        var id = Guid.NewGuid().ToString();
        var directory = Directory.CreateDirectory(Path.Combine(files.Root, id)).FullName;
        File.WriteAllText(Path.Combine(directory, "summary.json"),
            "{\"schema_version\":" + version + ",\"session_id\":\"" + id + "\",\"state\":\"active\",\"updated_ms\":" + updated + "}");
        File.WriteAllText(Path.Combine(directory, "events.jsonl"), "");

        using var diagnostics = new WindowsDiagnostics(files.Root);
        var recovered = diagnostics.Summary(id);
        Assert.Equal("idle", diagnostics.Status()["state"]!.GetValue<string>());
        Assert.Equal("interrupted", recovered["state"]!.GetValue<string>());
        Assert.True(recovered["incomplete"]!.GetValue<bool>());
    }

    [Fact]
    public async Task ConcurrentStartAndStopHaveExactlyOneOwner()
    {
        using var files = new DiagnosticFiles();
        using var diagnostics = new WindowsDiagnostics(files.Root);
        var starts = await Task.WhenAll(Enumerable.Range(0, 12).Select(_ => Task.Run(() =>
        {
            try { return diagnostics.Start(); }
            catch (InvalidOperationException) { return null; }
        })));
        var started = Assert.Single(starts, value => value is not null);
        var stops = await Task.WhenAll(Enumerable.Range(0, 12).Select(_ => Task.Run(() =>
        {
            try { return diagnostics.Stop(); }
            catch (InvalidOperationException) { return null; }
        })));
        var stopped = Assert.Single(stops, value => value is not null);

        Assert.Equal(started, stopped!["session_id"]!.GetValue<string>());
        Assert.Equal("stopped", stopped["state"]!.GetValue<string>());
        Assert.Single(diagnostics.Sessions());
    }

    [Fact]
    public void DisposeStopsTheSessionAndClosedManagerRejectsFurtherCollection()
    {
        using var files = new DiagnosticFiles();
        var diagnostics = new WindowsDiagnostics(files.Root);
        var id = diagnostics.Start();
        diagnostics.Dispose();
        diagnostics.Dispose();

        Assert.Throws<ObjectDisposedException>(() => diagnostics.Start());
        using var reopened = new WindowsDiagnostics(files.Root);
        Assert.Equal("stopped", reopened.Summary(id)["state"]!.GetValue<string>());
        Assert.False(reopened.Summary(id)["incomplete"]!.GetValue<bool>());
    }
}

internal sealed class DiagnosticFiles : IDisposable
{
    public string Parent { get; } = Path.Combine(Path.GetTempPath(), "guance-diagnostics-tests", Guid.NewGuid().ToString("N"));
    public string Root => Path.Combine(Parent, "process");

    public DiagnosticFiles() => Directory.CreateDirectory(Root);

    public void Dispose()
    {
        if (Directory.Exists(Parent)) Directory.Delete(Parent, recursive: true);
    }
}
