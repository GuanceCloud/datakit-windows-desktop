using System.Net.Http;
using Guance.Windows.Transport;

namespace Guance.Windows;

// Optional diagnostics owns these observers. Core never opens diagnostics files or
// forwards diagnostics failures to the business telemetry pipeline.
internal interface ISdkTrafficObserver
{
    ISdkTrafficAttemptObserver? BeginAttempt(string channel);
}

internal interface ISdkTrafficAttemptObserver
{
    void Complete(SdkTrafficAttemptResult result);
}

internal sealed record SdkTrafficAttemptResult(
    string Channel,
    DateTimeOffset StartedAtUtc,
    long DurationNanoseconds,
    string Outcome,
    int? HttpStatusCode,
    bool Retryable,
    long? RequestBodyBytes,
    bool RequestBodyComplete,
    int RequestSerializationCount,
    long? ResponseBodyBytes,
    bool ResponseBodyComplete,
    int? RetryOrdinal = null)
{
    // Counts completed application stream writes, not server receipts or wire
    // bytes. Custom HTTP handlers may decode responses before this boundary.
    public int? EventCount { get; init; }
    public string RequestByteSource => "application_stream";
    public string ResponseByteSource => "application_stream";
}

internal static class SdkTrafficBridge
{
    internal static readonly HttpRequestOptionsKey<SdkTrafficAttempt> AttemptKey = new("Guance.SdkTrafficAttempt");
    private static ISdkTrafficObserver? observer;
    private static readonly AsyncLocal<int?> retryOrdinal = new();

    public static bool TryAttach(ISdkTrafficObserver value) =>
        Interlocked.CompareExchange(ref observer, value, null) is null;

    public static void Detach(ISdkTrafficObserver value) =>
        Interlocked.CompareExchange(ref observer, null, value);

    // This is the SDK upload stream's ordinal, not a business event/batch ID.
    // No scope or ExecutionContext mutation is introduced while disabled.
    public static IDisposable? BeginRetryScope(RetryBackoff backoff) =>
        Volatile.Read(ref observer) is null ? null : new RetryScope(backoff.RetryOrdinal);

    public static SdkTrafficAttempt? BeginAttempt(string channel, int? eventCount = null)
    {
        var captured = Volatile.Read(ref observer);
        if (captured is null) return null;
        try
        {
            var sink = captured.BeginAttempt(channel);
            return sink is null ? null : new SdkTrafficAttempt(channel, sink, retryOrdinal.Value, eventCount);
        }
        catch
        {
            return null;
        }
    }

    public static Task<HttpResponseMessage> SendAsync(
        HttpClient client,
        HttpRequestMessage request,
        string channel,
        CancellationToken cancellationToken, int? eventCount = null)
    {
        var attempt = BeginAttempt(channel, eventCount);
        return attempt is null
            ? client.SendAsync(request, cancellationToken)
            : SendObservedAsync(client, request, attempt, cancellationToken);
    }

    private static async Task<HttpResponseMessage> SendObservedAsync(
        HttpClient client,
        HttpRequestMessage request,
        SdkTrafficAttempt attempt,
        CancellationToken cancellationToken)
    {
        try
        {
            request.Options.Set(AttemptKey, attempt);
            if (request.Content is { } content)
            {
                request.Content = SdkTrafficHttpContent.TryWrap(content, attempt.RequestBody);
            }

            // Keep HttpClient's default ResponseContentRead completion, timeout,
            // cancellation, buffering limits and exception behavior unchanged.
            var response = await client.SendAsync(request, cancellationToken).ConfigureAwait(false);
            var status = (int)response.StatusCode;
            attempt.Complete(status is >= 200 and < 300 ? "success" : "http_error", status,
                status is 408 or 429 or >= 500);
            return response;
        }
        catch (OperationCanceledException)
        {
            var canceled = cancellationToken.IsCancellationRequested;
            attempt.Complete(canceled ? "canceled" : "timeout", null, !canceled);
            throw;
        }
        catch (Exception ex)
        {
            attempt.Complete("transport_error", null, ex is HttpRequestException);
            throw;
        }
    }

    private sealed class RetryScope : IDisposable
    {
        private readonly int? previous = retryOrdinal.Value;
        public RetryScope(int value) => retryOrdinal.Value = value;
        public void Dispose() => retryOrdinal.Value = previous;
    }
}

internal sealed class SdkTrafficAttempt
{
    private readonly string channel;
    private readonly ISdkTrafficAttemptObserver observer;
    private readonly int? retryOrdinal;
    private readonly int? eventCount;
    private readonly DateTimeOffset startedAtUtc = DateTimeOffset.UtcNow;
    private readonly long startTimestamp = Clock.Timestamp();
    private int completed;
    private int httpStatusCode;

    public SdkTrafficAttempt(string channel, ISdkTrafficAttemptObserver observer, int? retryOrdinal = null, int? eventCount = null)
    {
        this.channel = channel;
        this.observer = observer;
        this.retryOrdinal = retryOrdinal;
        this.eventCount = eventCount;
    }

    public SdkTrafficBodyCounter RequestBody { get; } = new();
    public SdkTrafficBodyCounter ResponseBody { get; } = new();

    public void ObserveHttpStatus(int statusCode) => Volatile.Write(ref httpStatusCode, statusCode);

    public void Complete(string outcome, int? statusCode, bool retryable)
    {
        if (Interlocked.Exchange(ref completed, 1) != 0) return;
        try
        {
            var observedStatus = statusCode ?? Volatile.Read(ref httpStatusCode);
            observer.Complete(new SdkTrafficAttemptResult(channel, startedAtUtc,
                Clock.ElapsedNanoseconds(startTimestamp, Clock.Timestamp()), outcome,
                observedStatus == 0 ? null : observedStatus, retryable,
                RequestBody.Bytes, RequestBody.IsComplete, RequestBody.SerializationCount,
                ResponseBody.Bytes, ResponseBody.IsComplete, retryOrdinal) { EventCount = eventCount });
        }
        catch
        {
            // A broken/closed collector cannot change an upload's result.
        }
    }
}

internal sealed class SdkTrafficBodyCounter
{
    private long bytes;
    private int started;
    private int finished;

    public long? Bytes => Volatile.Read(ref started) == 0 ? null : Interlocked.Read(ref bytes);
    public int SerializationCount => Volatile.Read(ref started);
    public bool IsComplete => Volatile.Read(ref started) > 0 && Volatile.Read(ref started) == Volatile.Read(ref finished);
    public void BeginSerialization() => Interlocked.Increment(ref started);
    public void EndSerialization() => Interlocked.Increment(ref finished);
    public void Add(long count) => Interlocked.Add(ref bytes, count);
}
