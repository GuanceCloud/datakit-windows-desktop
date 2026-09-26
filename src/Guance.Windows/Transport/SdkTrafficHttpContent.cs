using System.IO;
using System.Net;
using System.Net.Http;

namespace Guance.Windows.Transport;

// Counts the actual copy boundary, never Content-Length or the supplied payload.
// Each repeated serialization contributes bytes to the same SDK send attempt.
internal sealed class SdkTrafficHttpContent : HttpContent
{
    private readonly HttpContent inner;
    private readonly SdkTrafficBodyCounter counter;

    private SdkTrafficHttpContent(HttpContent inner, SdkTrafficBodyCounter counter)
    {
        this.inner = inner;
        this.counter = counter;
        foreach (var header in inner.Headers)
        {
            Headers.TryAddWithoutValidation(header.Key, header.Value);
        }
    }

    public static HttpContent TryWrap(HttpContent content, SdkTrafficBodyCounter counter)
    {
        try { return new SdkTrafficHttpContent(content, counter); }
        catch { return content; }
    }

    protected override bool TryComputeLength(out long length)
    {
        var knownLength = inner.Headers.ContentLength;
        length = knownLength.GetValueOrDefault();
        return knownLength.HasValue;
    }

    protected override Task SerializeToStreamAsync(Stream stream, TransportContext? context) =>
        SerializeToStreamAsync(stream, context, CancellationToken.None);

    protected override async Task SerializeToStreamAsync(Stream stream, TransportContext? context, CancellationToken cancellationToken)
    {
        counter.BeginSerialization();
        using var observed = new ObservedWriteStream(stream, counter);
        await inner.CopyToAsync(observed, context, cancellationToken).ConfigureAwait(false);
        counter.EndSerialization();
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing) inner.Dispose();
        base.Dispose(disposing);
    }

    private sealed class ObservedWriteStream : Stream
    {
        private readonly Stream inner;
        private readonly SdkTrafficBodyCounter counter;

        public ObservedWriteStream(Stream inner, SdkTrafficBodyCounter counter)
        {
            this.inner = inner;
            this.counter = counter;
        }

        public override bool CanRead => inner.CanRead;
        public override bool CanSeek => inner.CanSeek;
        public override bool CanWrite => inner.CanWrite;
        public override bool CanTimeout => inner.CanTimeout;
        public override long Length => inner.Length;
        public override long Position { get => inner.Position; set => inner.Position = value; }
        public override int ReadTimeout { get => inner.ReadTimeout; set => inner.ReadTimeout = value; }
        public override int WriteTimeout { get => inner.WriteTimeout; set => inner.WriteTimeout = value; }
        public override void Flush() => inner.Flush();
        public override Task FlushAsync(CancellationToken cancellationToken) => inner.FlushAsync(cancellationToken);
        public override int Read(byte[] buffer, int offset, int count) => inner.Read(buffer, offset, count);
        public override long Seek(long offset, SeekOrigin origin) => inner.Seek(offset, origin);
        public override void SetLength(long value) => inner.SetLength(value);

        public override void Write(byte[] buffer, int offset, int count)
        {
            inner.Write(buffer, offset, count);
            counter.Add(count);
        }

        public override void Write(ReadOnlySpan<byte> buffer)
        {
            inner.Write(buffer);
            counter.Add(buffer.Length);
        }

        public override void WriteByte(byte value)
        {
            inner.WriteByte(value);
            counter.Add(1);
        }

        public override async Task WriteAsync(byte[] buffer, int offset, int count, CancellationToken cancellationToken)
        {
            await inner.WriteAsync(buffer, offset, count, cancellationToken).ConfigureAwait(false);
            counter.Add(count);
        }

        public override async ValueTask WriteAsync(ReadOnlyMemory<byte> buffer, CancellationToken cancellationToken = default)
        {
            await inner.WriteAsync(buffer, cancellationToken).ConfigureAwait(false);
            counter.Add(buffer.Length);
        }

        // Disposing this observation view never closes the transport's stream.
    }
}
