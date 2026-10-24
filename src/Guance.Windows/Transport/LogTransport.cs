using Guance.Windows.Queue;

namespace Guance.Windows.Transport;

internal sealed class LogTransport : ILogTransport
{
    private readonly LineProtocolTransport transport;
    private readonly SdkDataIdPackageGenerator packageIdGenerator = new();

    public LogTransport(GuanceConfig config)
    {
        transport = new LineProtocolTransport(config, RumConstants.LogWritePath);
    }

    public async Task<SendResult> SendAsync(
        IReadOnlyList<QueuedLogEvent> events,
        CancellationToken cancellationToken)
    {
        if (events.Count == 0)
        {
            return SendResult.Success(204);
        }

        var packageId = packageIdGenerator.Create(events.Count);
        var body = string.Concat(events.Select(item => SdkDataId.AddPackageId(item.Line, packageId)));
        var result = await transport.SendAsync(body, packageId, cancellationToken, events.Count).ConfigureAwait(false);
        if (result.StatusCode == 200)
        {
            packageIdGenerator.Advance();
        }

        return result;
    }

    public void Dispose() => transport.Dispose();
}
