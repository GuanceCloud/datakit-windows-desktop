using System.IO;

namespace Guance.Windows.Queue;

// A unique owner directory plus an OS-held handle avoids PID reuse and timeout races.
internal sealed class CacheOwner : IDisposable
{
    private readonly FileStream handle;
    public string DirectoryPath { get; }

    public CacheOwner(string ownersDirectory)
    {
        DirectoryPath = Path.Combine(ownersDirectory, Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(DirectoryPath);
        handle = new FileStream(Path.Combine(DirectoryPath, "owner.lock"), FileMode.CreateNew,
            FileAccess.ReadWrite, FileShare.None);
    }

    public static FileStream? TryLock(string directory)
    {
        try
        {
            // Missing lock means an owner is still being created; never create it on their behalf.
            return new FileStream(Path.Combine(directory, "owner.lock"), FileMode.Open,
                FileAccess.ReadWrite, FileShare.None);
        }
        catch (IOException) { return null; }
        catch (UnauthorizedAccessException) { return null; }
    }

    public void Dispose() => handle.Dispose();

    public static void RemoveEmpty(string directory)
    {
        try
        {
            foreach (var name in new[] { "active", "sending" })
            {
                var child = Path.Combine(directory, name);
                if (Directory.Exists(child)) Directory.Delete(child); // Only empty directories.
            }
            File.Delete(Path.Combine(directory, "owner.lock"));
            Directory.Delete(directory);
        }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
    }
}
