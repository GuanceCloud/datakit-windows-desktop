using System.Net.Http;

namespace Guance.Windows.Transport;

internal sealed class SdkTrafficHttpHandler : DelegatingHandler
{
    public SdkTrafficHttpHandler(HttpMessageHandler innerHandler) : base(innerHandler) { }

    internal static HttpClient CreateClient(GuanceConfig config)
    {
        var handler = config.HttpMessageHandlerFactory is null ? new HttpClientHandler() : config.HttpMessageHandlerFactory();
        var client = new HttpClient(new SdkTrafficHttpHandler(handler), disposeHandler: true);
        try
        {
            client.Timeout = config.HttpTimeout;
            return client;
        }
        catch
        {
            client.Dispose();
            throw;
        }
    }

    protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancellationToken)
    {
        // No async state machine is allocated for requests made while disabled.
        return request.Options.TryGetValue(SdkTrafficBridge.AttemptKey, out var attempt)
            ? SendObservedAsync(request, attempt, cancellationToken)
            : base.SendAsync(request, cancellationToken);
    }

    private async Task<HttpResponseMessage> SendObservedAsync(
        HttpRequestMessage request, SdkTrafficAttempt attempt, CancellationToken cancellationToken)
    {
        var response = await base.SendAsync(request, cancellationToken).ConfigureAwait(false);
        attempt.ObserveHttpStatus((int)response.StatusCode);
        if (response.Content is { } content)
        {
            response.Content = SdkTrafficHttpContent.TryWrap(content, attempt.ResponseBody);
        }
        return response;
    }
}
