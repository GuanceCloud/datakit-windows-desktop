using System.Collections.Concurrent;
using System.Diagnostics;
using System.Globalization;
using System.IO.Compression;
using System.Text;
using System.Text.Json;
using Microsoft.AspNetCore.Http.Features;
using Microsoft.Extensions.Logging;

var options = FakeIntakeOptions.Parse(args);
Directory.CreateDirectory(options.OutputDirectory);
const string WorkloadPage = """
<!doctype html>
<html>
<head><meta charset="utf-8"><title>Guance performance workload</title></head>
<body>
  <button id="action">Synthetic action</button>
  <input id="input" value="masked-performance-value">
  <div id="status">ready</div>
  <script>
    let sequence = 0;
    window.__guancePerformanceTimer = setInterval(async () => {
      sequence += 1;
      document.getElementById('status').textContent = `tick-${sequence}`;
      document.getElementById('action').click();
      try { await fetch(`/workload-resource?sequence=${sequence}`, { cache: 'no-store' }); } catch (_) {}
    }, 1000);
  </script>
</body>
</html>
""";
byte[] workloadPayload = Enumerable.Range(0, 4096).Select(index => (byte)(index % 251)).ToArray();

var builder = WebApplication.CreateBuilder(args);
builder.Logging.ClearProviders();
builder.WebHost.ConfigureKestrel(server =>
{
    server.ListenLocalhost(options.Port);
    server.Limits.MaxRequestBodySize = 16L * 1024 * 1024;
});

var app = builder.Build();
var state = new IntakeState(options.OutputDirectory, options.InitialStatusCode, options.DelayMilliseconds);
app.Lifetime.ApplicationStopping.Register(state.Dispose);

app.MapGet("/__health", () => Results.Json(new
{
    ready = true,
    statusCode = state.StatusCode,
    delayMilliseconds = state.DelayMilliseconds
}));

app.MapPost("/__control/status/{statusCode:int}", (int statusCode) =>
{
    if (statusCode is < 100 or > 599)
    {
        return Results.BadRequest();
    }

    state.StatusCode = statusCode;
    return Results.Json(new { statusCode });
});

app.MapGet("/__stats", () => Results.Json(state.Snapshot()));

app.MapPost("/__shutdown", (IHostApplicationLifetime lifetime) =>
{
    lifetime.StopApplication();
    return Results.Accepted();
});

app.MapGet("/workload.html", () => Results.Content(WorkloadPage, "text/html", Encoding.UTF8));
app.MapGet("/workload-resource", () => Results.Bytes(workloadPayload, "application/octet-stream"));

app.MapFallback(async context =>
{
    var started = Stopwatch.GetTimestamp();
    var (compressedBytes, uncompressedBytes) = await CountBodyBytesAsync(context.Request, context.RequestAborted);
    var flow = ClassifyFlow(context.Request.Path.Value);
    var traceHeaders = HasTraceHeaders(context.Request.Headers);
    var statusCode = state.StatusCode;
    var delayMilliseconds = state.DelayMilliseconds;
    if (delayMilliseconds > 0)
    {
        await Task.Delay(delayMilliseconds);
    }

    state.Record(new RequestMetric(
        DateTimeOffset.UtcNow,
        flow,
        compressedBytes,
        uncompressedBytes,
        statusCode,
        context.Request.Headers["Content-Encoding"].ToString(),
        traceHeaders,
        Stopwatch.GetElapsedTime(started).TotalMilliseconds));

    context.Response.StatusCode = statusCode;
    context.Response.ContentType = "text/plain";
    await context.Response.WriteAsync(statusCode is >= 200 and < 300 ? "ok" : "rejected");
});

await app.RunAsync();

static async Task<(long Encoded, long Decoded)> CountBodyBytesAsync(HttpRequest request, CancellationToken cancellationToken)
{
    // Count actual body reads before decompression; Content-Length is only a declaration.
    using var encoded = new ReceivedBodyStream(request.Body);
    Stream source = encoded;
    var encoding = request.Headers["Content-Encoding"].ToString();
    if (encoding.Contains("gzip", StringComparison.OrdinalIgnoreCase))
    {
        source = new GZipStream(source, CompressionMode.Decompress, leaveOpen: true);
    }
    else if (encoding.Contains("deflate", StringComparison.OrdinalIgnoreCase))
    {
        source = new ZLibStream(source, CompressionMode.Decompress, leaveOpen: true);
    }
    else if (encoding.Contains("br", StringComparison.OrdinalIgnoreCase))
    {
        source = new BrotliStream(source, CompressionMode.Decompress, leaveOpen: true);
    }

    try
    {
        var buffer = new byte[32 * 1024];
        long total = 0;
        while (true)
        {
            var read = await source.ReadAsync(buffer, cancellationToken);
            if (read == 0)
            {
                return (encoded.BytesRead, total);
            }

            total += read;
        }
    }
    finally
    {
        if (!ReferenceEquals(source, encoded))
        {
            await source.DisposeAsync();
        }
    }
}

static string ClassifyFlow(string? path)
{
    path ??= string.Empty;
    if (path.Contains("replay", StringComparison.OrdinalIgnoreCase))
    {
        return "replay";
    }

    if (path.Contains("logging", StringComparison.OrdinalIgnoreCase) ||
        path.Contains("/log", StringComparison.OrdinalIgnoreCase))
    {
        return "log";
    }

    if (path.Contains("trace", StringComparison.OrdinalIgnoreCase))
    {
        return "trace";
    }

    if (path.Contains("rum", StringComparison.OrdinalIgnoreCase))
    {
        return "rum";
    }

    return "other";
}

static bool HasTraceHeaders(IHeaderDictionary headers)
{
    string[] names =
    [
        "traceparent",
        "tracestate",
        "x-datadog-trace-id",
        "x-datadog-parent-id",
        "x-b3-traceid",
        "b3",
        "uber-trace-id",
        "sw8"
    ];
    return names.Any(headers.ContainsKey);
}

internal sealed record FakeIntakeOptions(
    int Port,
    string OutputDirectory,
    int InitialStatusCode,
    int DelayMilliseconds)
{
    public static FakeIntakeOptions Parse(string[] args)
    {
        var values = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        for (var index = 0; index < args.Length; index++)
        {
            if (!args[index].StartsWith("--", StringComparison.Ordinal) || index + 1 >= args.Length)
            {
                continue;
            }

            values[args[index][2..]] = args[++index];
        }

        var port = values.TryGetValue("port", out var rawPort) && int.TryParse(rawPort, out var parsedPort)
            ? parsedPort
            : 43180;
        var output = values.TryGetValue("output", out var rawOutput)
            ? Path.GetFullPath(rawOutput)
            : Path.GetFullPath(Path.Combine("artifacts", "performance", "fake-intake"));
        var status = values.TryGetValue("status", out var rawStatus) && int.TryParse(rawStatus, out var parsedStatus)
            ? parsedStatus
            : StatusCodes.Status202Accepted;
        var delayMilliseconds = values.TryGetValue("delay-ms", out var rawDelay) && int.TryParse(rawDelay, out var parsedDelay)
            ? parsedDelay
            : 0;
        if (delayMilliseconds is < 0 or > 300_000)
        {
            throw new ArgumentOutOfRangeException(nameof(delayMilliseconds));
        }
        return new FakeIntakeOptions(port, output, status, delayMilliseconds);
    }
}

internal sealed class IntakeState : IDisposable
{
    private readonly ConcurrentDictionary<string, FlowCounters> flows = new(StringComparer.Ordinal);
    private readonly StreamWriter writer;
    private readonly object writerGate = new();
    private int statusCode;
    private readonly int delayMilliseconds;

    public IntakeState(string outputDirectory, int initialStatusCode, int initialDelayMilliseconds)
    {
        statusCode = initialStatusCode;
        delayMilliseconds = initialDelayMilliseconds;
        writer = new StreamWriter(Path.Combine(outputDirectory, "requests.csv"), append: false, new UTF8Encoding(false));
        writer.WriteLine("timestamp_utc,flow,compressed_bytes,uncompressed_bytes,status_code,content_encoding,trace_headers,processing_ms");
        writer.Flush();
    }

    public int StatusCode
    {
        get => Volatile.Read(ref statusCode);
        set => Volatile.Write(ref statusCode, value);
    }

    public int DelayMilliseconds => delayMilliseconds;

    public void Record(RequestMetric metric)
    {
        flows.GetOrAdd(metric.Flow, static _ => new FlowCounters()).Add(metric);
        lock (writerGate)
        {
            writer.WriteLine(string.Join(",",
                metric.Timestamp.ToString("O", CultureInfo.InvariantCulture),
                metric.Flow,
                metric.CompressedBytes.ToString(CultureInfo.InvariantCulture),
                metric.UncompressedBytes.ToString(CultureInfo.InvariantCulture),
                metric.StatusCode.ToString(CultureInfo.InvariantCulture),
                Csv(metric.ContentEncoding),
                metric.TraceHeaders ? "true" : "false",
                metric.ProcessingMilliseconds.ToString("F3", CultureInfo.InvariantCulture)));
            writer.Flush();
        }
    }

    public object Snapshot() => new
    {
        timestamp = DateTimeOffset.UtcNow,
        statusCode = StatusCode,
        delayMilliseconds = DelayMilliseconds,
        flows = flows.OrderBy(item => item.Key).ToDictionary(item => item.Key, item => item.Value.Snapshot())
    };

    public void Dispose()
    {
        lock (writerGate)
        {
            writer.Dispose();
        }
    }

    private static string Csv(string value) => '"' + value.Replace("\"", "\"\"") + '"';
}

internal sealed class FlowCounters
{
    private long requestCount;
    private long compressedBytes;
    private long uncompressedBytes;
    private long successCount;
    private long failureCount;
    private long traceHeaderCount;
    private long minimumRequestBytes = long.MaxValue;
    private long maximumRequestBytes;

    public void Add(RequestMetric metric)
    {
        Interlocked.Increment(ref requestCount);
        Interlocked.Add(ref compressedBytes, metric.CompressedBytes);
        Interlocked.Add(ref uncompressedBytes, metric.UncompressedBytes);
        if (metric.StatusCode is >= 200 and < 300)
        {
            Interlocked.Increment(ref successCount);
        }
        else
        {
            Interlocked.Increment(ref failureCount);
        }
        if (metric.TraceHeaders)
        {
            Interlocked.Increment(ref traceHeaderCount);
        }

        UpdateMinimum(ref minimumRequestBytes, metric.CompressedBytes);
        UpdateMaximum(ref maximumRequestBytes, metric.CompressedBytes);
    }

    public object Snapshot()
    {
        var count = Interlocked.Read(ref requestCount);
        return new
        {
            requestCount = count,
            compressedBytes = Interlocked.Read(ref compressedBytes),
            uncompressedBytes = Interlocked.Read(ref uncompressedBytes),
            successCount = Interlocked.Read(ref successCount),
            failureCount = Interlocked.Read(ref failureCount),
            traceHeaderCount = Interlocked.Read(ref traceHeaderCount),
            minimumRequestBytes = count == 0 ? 0 : Interlocked.Read(ref minimumRequestBytes),
            maximumRequestBytes = Interlocked.Read(ref maximumRequestBytes)
        };
    }

    private static void UpdateMinimum(ref long target, long value)
    {
        long current;
        do
        {
            current = Volatile.Read(ref target);
            if (value >= current)
            {
                return;
            }
        }
        while (Interlocked.CompareExchange(ref target, value, current) != current);
    }

    private static void UpdateMaximum(ref long target, long value)
    {
        long current;
        do
        {
            current = Volatile.Read(ref target);
            if (value <= current)
            {
                return;
            }
        }
        while (Interlocked.CompareExchange(ref target, value, current) != current);
    }
}

internal sealed record RequestMetric(
    DateTimeOffset Timestamp,
    string Flow,
    long CompressedBytes,
    long UncompressedBytes,
    int StatusCode,
    string ContentEncoding,
    bool TraceHeaders,
    double ProcessingMilliseconds);
