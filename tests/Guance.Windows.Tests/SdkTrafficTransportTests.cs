using System.Collections.Concurrent;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Net.Http;
using System.Net.Sockets;
using System.Text;
using Guance.Windows.Queue;
using Guance.Windows.SessionReplay;
using Guance.Windows.Transport;
using Xunit;

namespace Guance.Windows.Tests;

[CollectionDefinition("SdkTraffic", DisableParallelization = true)]
public sealed class SdkTrafficCollection { }

[Collection("SdkTraffic")]
public sealed class SdkTrafficTransportTests
{
    private static readonly QueuedRumEvent[] RumItems = { new(1, "view a=1i 1\n", DateTimeOffset.UtcNow) };

    [Theory]
    [InlineData(202, "success")]
    [InlineData(500, "http_error")]
    public async Task BatchCountIsRecordedOnTheActualAttempt(int status, string outcome)
    {
        using var observer = new RecordingObserver();
        using var transport = new DatawayTransport(Config(new DelegateHandler((_, _) =>
            Task.FromResult(new HttpResponseMessage((HttpStatusCode)status)))));
        await transport.SendAsync(new[] { RumItems[0], RumItems[0], RumItems[0] }, CancellationToken.None);
        var attempt = Assert.Single(observer.Results);
        Assert.Equal(3, attempt.EventCount);
        Assert.Equal(outcome, attempt.Outcome);
    }

    [Fact]
    public async Task DisabledAndThrowingObservers_PreserveOriginalContentAndSuccess()
    {
        Assert.Null(SdkTrafficBridge.BeginAttempt("rum"));
        using var transport = new DatawayTransport(Config(new DelegateHandler((request, _) =>
        {
            Assert.IsType<StringContent>(request.Content);
            return Task.FromResult(new HttpResponseMessage(HttpStatusCode.Accepted));
        })));
        Assert.True((await transport.SendAsync(RumItems, CancellationToken.None)).DeleteFromQueue);

        var observer = new ThrowingObserver();
        Assert.True(SdkTrafficBridge.TryAttach(observer));
        try { Assert.True((await transport.SendAsync(RumItems, CancellationToken.None)).DeleteFromQueue); }
        finally { SdkTrafficBridge.Detach(observer); }
    }

    [Theory]
    [InlineData(false)]
    [InlineData(true)]
    public async Task Loopback_CountsSerializedRequestAndResponse_WithCompression(bool compress)
    {
        byte[]? received = null;
        using var server = new LoopbackServer(1, (index, body) =>
        {
            received = body;
            return "HTTP/1.1 202 Accepted\r\nContent-Length: 7\r\nConnection: close\r\n\r\nreply42";
        });
        using var observer = new RecordingObserver();
        using var transport = new DatawayTransport(new GuanceConfig
        {
            DatakitUrl = server.Url,
            RumAppId = "app",
            CompressIntakeRequests = compress
        });
        var result = await transport.SendAsync(RumItems, CancellationToken.None);
        await server.Completion;

        Assert.True(result.DeleteFromQueue);
        var observed = Assert.Single(observer.Results);
        Assert.Equal("rum", observed.Channel);
        Assert.Equal("success", observed.Outcome);
        Assert.Equal(202, observed.HttpStatusCode);
        Assert.Equal(received!.LongLength, observed.RequestBodyBytes);
        Assert.Equal(7, observed.ResponseBodyBytes);
        Assert.True(observed.RequestBodyComplete);
        Assert.True(observed.ResponseBodyComplete);
        Assert.Equal("application_stream", observed.RequestByteSource);
        Assert.Equal("application_stream", observed.ResponseByteSource);
        Assert.Equal(1, observed.RequestSerializationCount);
        Assert.True(observed.DurationNanoseconds > 0);
        if (compress)
        {
            using var stream = new ZLibStream(new MemoryStream(received), CompressionMode.Decompress);
            using var reader = new StreamReader(stream);
            Assert.Equal(RumItems[0].Line, await reader.ReadToEndAsync());
        }
        else Assert.Equal(Encoding.UTF8.GetBytes(RumItems[0].Line), received);
    }

    [Fact]
    public async Task Loopback_RedirectReserializationsBelongToOneAttempt()
    {
        var lengths = new List<int>();
        using var server = new LoopbackServer(2, (index, body) =>
        {
            lengths.Add(body.Length);
            return index == 0
                ? "HTTP/1.1 307 Temporary Redirect\r\nLocation: /redirected\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"
                : "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok";
        });
        using var observer = new RecordingObserver();
        using var transport = new DatawayTransport(new GuanceConfig
        {
            DatakitUrl = server.Url, RumAppId = "app", CompressIntakeRequests = false
        });
        Assert.True((await transport.SendAsync(RumItems, CancellationToken.None)).DeleteFromQueue);
        await server.Completion;

        var observed = Assert.Single(observer.Results);
        Assert.Equal(2, lengths.Count);
        Assert.Equal(lengths.Sum(), observed.RequestBodyBytes);
        Assert.Equal(2, observed.RequestSerializationCount);
        Assert.Equal(2, observed.ResponseBodyBytes);
    }

    [Theory]
    [InlineData(200)]
    [InlineData(204)]
    public async Task Loopback_EmptyCompletedResponseIsMeasuredZero(int statusCode)
    {
        using var server = new LoopbackServer(1, (_, _) =>
            $"HTTP/1.1 {statusCode} OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        using var observer = new RecordingObserver();
        using var transport = new DatawayTransport(new GuanceConfig
        {
            DatakitUrl = server.Url, RumAppId = "app", CompressIntakeRequests = false
        });

        Assert.True((await transport.SendAsync(RumItems, CancellationToken.None)).DeleteFromQueue);
        await server.Completion;
        var observed = Assert.Single(observer.Results);
        Assert.Equal(0, observed.ResponseBodyBytes);
        Assert.True(observed.ResponseBodyComplete);
    }

    [Fact]
    public async Task PartialResponse_RetainsHttpStatusAndCompletedWritesWithoutChangingRetryResult()
    {
        using var observer = new RecordingObserver();
        using var transport = new DatawayTransport(Config(new DelegateHandler(async (request, token) =>
        {
            await request.Content!.CopyToAsync(Stream.Null, token);
            return new HttpResponseMessage(HttpStatusCode.OK) { Content = new PartialContent() };
        })));

        var result = await transport.SendAsync(RumItems, CancellationToken.None);
        Assert.True(result.RetryLater);
        Assert.Null(result.StatusCode);
        var observed = Assert.Single(observer.Results);
        Assert.Equal("transport_error", observed.Outcome);
        Assert.Equal(200, observed.HttpStatusCode);
        Assert.True(observed.Retryable);
        Assert.Equal(3, observed.ResponseBodyBytes);
        Assert.False(observed.ResponseBodyComplete);
        Assert.True(observed.RequestBodyComplete);
    }

    [Fact]
    public async Task UnobservedWrites_AreUnavailableEvenWithKnownContentLength()
    {
        using var observer = new RecordingObserver();
        using var transport = new DatawayTransport(Config(new DelegateHandler((request, _) =>
        {
            Assert.True(request.Content!.Headers.ContentLength > 0);
            throw new HttpRequestException("private endpoint or token must not be observed");
        })));

        Assert.True((await transport.SendAsync(RumItems, CancellationToken.None)).RetryLater);
        var observed = Assert.Single(observer.Results);
        Assert.Null(observed.RequestBodyBytes);
        Assert.Null(observed.ResponseBodyBytes);
        Assert.False(observed.RequestBodyComplete);
        Assert.Equal(0, observed.RequestSerializationCount);
    }

    [Fact]
    public async Task FailedWrite_DoesNotCountRequestedLength()
    {
        using var observer = new RecordingObserver();
        using var transport = new DatawayTransport(Config(new DelegateHandler(async (request, token) =>
        {
            await request.Content!.CopyToAsync(new FailingWriteStream(), token);
            return new HttpResponseMessage(HttpStatusCode.OK);
        })));

        Assert.True((await transport.SendAsync(RumItems, CancellationToken.None)).RetryLater);
        var observed = Assert.Single(observer.Results);
        Assert.Equal(0, observed.RequestBodyBytes);
        Assert.False(observed.RequestBodyComplete);
        Assert.Equal(1, observed.RequestSerializationCount);
    }

    [Fact]
    public async Task TimeoutAndCallerCancellation_KeepExistingPolicy()
    {
        using var observer = new RecordingObserver();
        using (var transport = new DatawayTransport(Config(new DelegateHandler((_, _) => throw new OperationCanceledException()))))
        {
            Assert.True((await transport.SendAsync(RumItems, CancellationToken.None)).RetryLater);
        }
        Assert.Equal("timeout", observer.Results.Single().Outcome);
        using var cancellation = new CancellationTokenSource();
        using (var transport = new DatawayTransport(Config(new DelegateHandler((_, _) =>
        {
            cancellation.Cancel();
            throw new OperationCanceledException(cancellation.Token);
        }))))
        {
            await Assert.ThrowsAnyAsync<OperationCanceledException>(() => transport.SendAsync(RumItems, cancellation.Token));
        }
        Assert.Equal(new[] { "timeout", "canceled" }, observer.Results.Select(result => result.Outcome));
        Assert.False(observer.Results.Last().Retryable);
    }

    [Fact]
    public async Task ChannelsAndRetryableResponses_DescribeOnlyExecutedAttempts()
    {
        using var observer = new RecordingObserver();
        static HttpMessageHandler Handler() => new DelegateHandler(async (request, token) =>
        {
            Assert.True(request.Options.TryGetValue(HttpInstrumentationMarks.SuppressResourceInstrumentation, out var suppressed));
            Assert.True(suppressed);
            await request.Content!.CopyToAsync(Stream.Null, token);
            var response = new HttpResponseMessage(HttpStatusCode.TooManyRequests) { Content = new StringContent("retry") };
            response.Headers.RetryAfter = new System.Net.Http.Headers.RetryConditionHeaderValue(TimeSpan.FromSeconds(7));
            return response;
        });
        using var log = new LogTransport(Config(Handler()));
        using var replay = new SessionReplayTransport(Config(Handler()));
        var logResult = await log.SendAsync(new[] { new QueuedLogEvent(1, "log a=1i 1\n", DateTimeOffset.UtcNow) }, CancellationToken.None);
        var replayResult = await replay.SendAsync(new QueuedSessionReplaySegment(1, "application/octet-stream", new byte[12], DateTimeOffset.UtcNow, 12), CancellationToken.None);
        Assert.Equal(TimeSpan.FromSeconds(7), logResult.RetryAfter);
        Assert.Equal(TimeSpan.FromSeconds(7), replayResult.RetryAfter);
        Assert.Equal(new[] { "log", "replay" }, observer.Results.Select(result => result.Channel));
        Assert.All(observer.Results, result =>
        {
            Assert.Equal("http_error", result.Outcome);
            Assert.True(result.Retryable);
        });
    }

    [Fact]
    public async Task EmptyBatch_DoesNotCreateAttempt()
    {
        using var observer = new RecordingObserver();
        using var transport = new DatawayTransport(Config(new DelegateHandler((_, _) => throw new InvalidOperationException())));
        Assert.True((await transport.SendAsync(Array.Empty<QueuedRumEvent>(), CancellationToken.None)).DeleteFromQueue);
        Assert.Empty(observer.Results);
    }

    [Fact]
    public async Task RetryScope_ReportsOnlyExecutedStreamOrdinals_AndRestoresUnknownContext()
    {
        var backoff = new RetryBackoff(TimeSpan.FromSeconds(1));
        Assert.Null(SdkTrafficBridge.BeginRetryScope(backoff));
        using var observer = new RecordingObserver();
        using var transport = new DatawayTransport(Config(new DelegateHandler((_, _) =>
            Task.FromResult(new HttpResponseMessage(HttpStatusCode.ServiceUnavailable)))));

        using (SdkTrafficBridge.BeginRetryScope(backoff))
            Assert.True((await transport.SendAsync(RumItems, CancellationToken.None)).RetryLater);

        backoff.ScheduleRetry(TimeSpan.FromMinutes(1));
        Assert.False(backoff.CanAttemptNow());
        Assert.Single(observer.Results); // Scheduling/delay alone emits no attempt.
        using (SdkTrafficBridge.BeginRetryScope(backoff))
            Assert.True((await transport.SendAsync(RumItems, CancellationToken.None)).RetryLater);
        await transport.SendAsync(RumItems, CancellationToken.None);

        Assert.Equal(new int?[] { 0, 1, null }, observer.Results.Select(result => result.RetryOrdinal));
        for (var i = 1; i < 12; i++) backoff.ScheduleRetry();
        Assert.Equal(12, backoff.RetryOrdinal);
        backoff.Reset();
        Assert.Equal(0, backoff.RetryOrdinal);
    }

    [Fact]
    public void DetachAndRestart_PreserveCapturedSink_AndCompletionIsIdempotent()
    {
        using var first = new RecordingObserver();
        var attempt = Assert.IsType<SdkTrafficAttempt>(SdkTrafficBridge.BeginAttempt("rum"));
        first.Dispose();
        using var second = new RecordingObserver();
        SdkTrafficBridge.Detach(first);
        attempt.Complete("success", 200, false);
        attempt.Complete("transport_error", null, true);
        Assert.Single(first.Results);
        Assert.Empty(second.Results);
        Assert.NotNull(SdkTrafficBridge.BeginAttempt("log"));
    }

    [Fact]
    public async Task ThrowingCompletion_DoesNotAffectBusinessSuccess()
    {
        var observer = new ThrowingCompletionObserver();
        Assert.True(SdkTrafficBridge.TryAttach(observer));
        try
        {
            using var transport = new DatawayTransport(Config(new DelegateHandler((_, _) =>
                Task.FromResult(new HttpResponseMessage(HttpStatusCode.Accepted)))));
            Assert.True((await transport.SendAsync(RumItems, CancellationToken.None)).DeleteFromQueue);
        }
        finally { SdkTrafficBridge.Detach(observer); }
    }

    private static GuanceConfig Config(HttpMessageHandler handler) => new()
    {
        DatakitUrl = "http://127.0.0.1:1", RumAppId = "app", CompressIntakeRequests = false,
        HttpMessageHandlerFactory = () => handler
    };

    private sealed class RecordingObserver : ISdkTrafficObserver, ISdkTrafficAttemptObserver, IDisposable
    {
        public ConcurrentQueue<SdkTrafficAttemptResult> Results { get; } = new();
        public RecordingObserver() => Assert.True(SdkTrafficBridge.TryAttach(this));
        public ISdkTrafficAttemptObserver BeginAttempt(string channel) => this;
        public void Complete(SdkTrafficAttemptResult result) => Results.Enqueue(result);
        public void Dispose() => SdkTrafficBridge.Detach(this);
    }

    private sealed class ThrowingObserver : ISdkTrafficObserver
    {
        public ISdkTrafficAttemptObserver BeginAttempt(string channel) => throw new IOException("collector unavailable");
    }

    private sealed class ThrowingCompletionObserver : ISdkTrafficObserver, ISdkTrafficAttemptObserver
    {
        public ISdkTrafficAttemptObserver BeginAttempt(string channel) => this;
        public void Complete(SdkTrafficAttemptResult result) => throw new IOException("collector unavailable");
    }

    private sealed class DelegateHandler : HttpMessageHandler
    {
        private readonly Func<HttpRequestMessage, CancellationToken, Task<HttpResponseMessage>> send;
        public DelegateHandler(Func<HttpRequestMessage, CancellationToken, Task<HttpResponseMessage>> send) => this.send = send;
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancellationToken) => send(request, cancellationToken);
    }

    private sealed class PartialContent : HttpContent
    {
        protected override bool TryComputeLength(out long length) { length = 6; return true; }
        protected override async Task SerializeToStreamAsync(Stream stream, TransportContext? context)
        {
            await stream.WriteAsync(new byte[] { 1, 2, 3 });
            throw new HttpRequestException("response stream failed after a completed write");
        }
    }

    private sealed class FailingWriteStream : MemoryStream
    {
        public override ValueTask WriteAsync(ReadOnlyMemory<byte> buffer, CancellationToken cancellationToken = default) =>
            ValueTask.FromException(new IOException("write failed before completion"));
        public override Task WriteAsync(byte[] buffer, int offset, int count, CancellationToken cancellationToken) =>
            Task.FromException(new IOException("write failed before completion"));
    }

    private sealed class LoopbackServer : IDisposable
    {
        private readonly TcpListener listener = new(IPAddress.Loopback, 0);
        private readonly CancellationTokenSource timeout = new(TimeSpan.FromSeconds(15));
        public string Url { get; }
        public Task Completion { get; }

        public LoopbackServer(int requests, Func<int, byte[], string> response)
        {
            listener.Start();
            Url = $"http://127.0.0.1:{((IPEndPoint)listener.LocalEndpoint).Port}";
            Completion = ServeAsync(requests, response);
        }

        private async Task ServeAsync(int requests, Func<int, byte[], string> response)
        {
            for (var index = 0; index < requests; index++)
            {
                using var client = await listener.AcceptTcpClientAsync(timeout.Token);
                using var stream = client.GetStream();
                var header = new StringBuilder();
                var single = new byte[1];
                while (!header.ToString().EndsWith("\r\n\r\n", StringComparison.Ordinal))
                {
                    if (header.Length >= 64 * 1024 || await stream.ReadAsync(single, timeout.Token) != 1)
                        throw new IOException("Invalid controlled request header.");
                    header.Append((char)single[0]);
                }
                var contentLength = header.ToString().Split("\r\n").Single(line => line.StartsWith("Content-Length:", StringComparison.OrdinalIgnoreCase));
                var body = new byte[int.Parse(contentLength.Split(':')[1].Trim(), System.Globalization.CultureInfo.InvariantCulture)];
                await stream.ReadExactlyAsync(body, timeout.Token);
                await stream.WriteAsync(Encoding.ASCII.GetBytes(response(index, body)), timeout.Token);
            }
        }

        public void Dispose()
        {
            timeout.Cancel();
            listener.Stop();
            timeout.Dispose();
        }
    }
}
