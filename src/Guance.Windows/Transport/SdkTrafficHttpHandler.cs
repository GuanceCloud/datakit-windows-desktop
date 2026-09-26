using System.Net.Http;

namespace Guance.Windows.Transport;

internal sealed class SdkTrafficHttpHandler : DelegatingHandler
{
    public SdkTrafficHttpHandler(HttpMessageHandler innerHandler) : base(innerHandler) { }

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
