using System.IO;
using System.Text;
using System.Text.RegularExpressions;

namespace Guance.Windows.Performance.ManagedWpfHost;

internal sealed partial class TokenLeakGuard : IDisposable
{
    private readonly string token;
    private readonly StreamWriter diagnostics;
    private readonly object gate = new();
    private int leakCount;

    public TokenLeakGuard(string token, string outputDirectory)
    {
        this.token = token;
        diagnostics = new StreamWriter(
            Path.Combine(outputDirectory, "sdk-diagnostics.log"),
            append: false,
            new UTF8Encoding(false));
    }

    public int LeakCount => Volatile.Read(ref leakCount);

    public void Record(DateTimeOffset timestamp, string level, string source, string message, Exception? exception = null)
    {
        var combined = exception is null ? message : message + Environment.NewLine + exception;
        var leaked = !string.IsNullOrEmpty(token) && combined.Contains(token, StringComparison.Ordinal);
        if (leaked)
        {
            Interlocked.Increment(ref leakCount);
        }

        var safe = leaked ? "[TOKEN_LEAK_DETECTED: content suppressed]" : Redact(combined);
        lock (gate)
        {
            diagnostics.WriteLine($"{timestamp:O} [{level}] {source}: {safe}");
            diagnostics.Flush();
        }
    }

    public string Redact(string value)
    {
        var safe = TokenQueryRegex().Replace(value, "token=redacted");
        if (!string.IsNullOrEmpty(token))
        {
            safe = safe.Replace(token, "redacted", StringComparison.Ordinal);
        }

        return safe;
    }

    public void Dispose()
    {
        lock (gate)
        {
            diagnostics.Dispose();
        }
    }

    [GeneratedRegex("(?i)token=[^&\\s\\\"']+")]
    private static partial Regex TokenQueryRegex();
}
