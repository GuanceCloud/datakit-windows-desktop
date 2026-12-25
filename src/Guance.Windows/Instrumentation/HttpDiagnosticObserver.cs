using System.Diagnostics;
using System.Net.Http;
using System.Reflection;

namespace Guance.Windows;

internal sealed class HttpDiagnosticObserver : IObserver<DiagnosticListener>, IObserver<KeyValuePair<string, object?>>, IDisposable
{
    private readonly GuanceClient client;
    private readonly object gate = new();
    private volatile bool disposed;
    private readonly List<IDisposable> subscriptions = new();

    internal bool IsDisposed => disposed;
    // A live request must not root the observer or its client through the dependent handle.
    internal object Identity { get; } = new();

    public HttpDiagnosticObserver(GuanceClient client)
    {
        this.client = client;
    }

    public void OnNext(DiagnosticListener value)
    {
        if (value.Name == "HttpHandlerDiagnosticListener")
        {
            lock (gate)
            {
                if (!disposed) subscriptions.Add(value.Subscribe(this));
            }
        }
    }

    public void OnNext(KeyValuePair<string, object?> value)
    {
        if (disposed) return;
        switch (value.Key)
        {
            case "System.Net.Http.HttpRequestOut.Start":
                OnRequestStart(value.Value);
                break;
            case "System.Net.Http.HttpRequestOut.Stop":
                OnRequestStop(value.Value);
                break;
            case "System.Net.Http.Exception":
                OnRequestException(value.Value);
                break;
        }
    }

    public void OnCompleted() { }
    public void OnError(Exception error) { }

    public void Dispose()
    {
        lock (gate)
        {
            if (disposed) return;
            disposed = true;
        }
        client.CancelObservedResources(this);
        foreach (var subscription in subscriptions) subscription.Dispose();
        subscriptions.Clear();
    }

    private void OnRequestStart(object? payload)
    {
        var request = GetProperty<HttpRequestMessage>(payload, "Request");
        if (request is null || ShouldSuppress(request))
        {
            return;
        }

        var traceContext = TraceContextFactory.Create(client.Config, request);
        if (!TraceContextFactory.TryApply(request, traceContext))
        {
            traceContext = null;
        }
        client.StartObservedResource(this, request,
            client.Config.Trace.EnableLinkRumData ? traceContext?.TraceId : null,
            client.Config.Trace.EnableLinkRumData ? traceContext?.SpanId : null);
    }

    private void OnRequestStop(object? payload)
    {
        var request = GetProperty<HttpRequestMessage>(payload, "Request");
        if (request is null || client.TakeObservedResource(request, this) is not { } resource)
        {
            return;
        }

        var response = GetProperty<HttpResponseMessage>(payload, "Response");
        client.CompleteResource(
            resource.Resource,
            response is null ? 0 : (int)response.StatusCode,
            responseSize: response?.Content.Headers.ContentLength ?? -1,
            requestSize: request.Content?.Headers.ContentLength ?? -1,
            resourceType: DetectResourceType(request, response),
            requestHeader: HttpHeaderRedactor.FormatRaw(request.Headers, request.Content?.Headers),
            responseHeader: response is null ? null : HttpHeaderRedactor.FormatRaw(response.Headers, response.Content.Headers),
            properties: CreateResourceProperties(request, response, resource, exception: null));
    }

    private void OnRequestException(object? payload)
    {
        var request = GetProperty<HttpRequestMessage>(payload, "Request");
        if (request is null || ShouldSuppress(request) || client.TakeObservedResource(request, this) is not { } resource)
        {
            return;
        }

        var exception = GetProperty<Exception>(payload, "Exception");
        client.CompleteResource(
            resource.Resource,
            0,
            resourceType: DetectResourceType(request, null),
            errorStack: exception?.ToString(),
            errorMessage: exception?.Message,
            properties: CreateResourceProperties(request, null, resource, exception));
    }

    private static T? GetProperty<T>(object? source, string propertyName) where T : class
    {
        if (source is null)
        {
            return null;
        }

        return source.GetType().GetRuntimeProperty(propertyName)?.GetValue(source) as T;
    }

    private static bool IsManuallyInstrumented(HttpRequestMessage request)
    {
        return request.Options.TryGetValue(HttpInstrumentationMarks.ManualHandlerInstrumented, out var instrumented) && instrumented;
    }

    private static bool ShouldSuppress(HttpRequestMessage request)
    {
        return IsManuallyInstrumented(request) ||
               (request.Options.TryGetValue(HttpInstrumentationMarks.SuppressResourceInstrumentation, out var suppressed) && suppressed);
    }

    private static string DetectResourceType(HttpRequestMessage request, HttpResponseMessage? response)
    {
        var mediaType = request.Content?.Headers.ContentType?.MediaType ??
                        response?.Content.Headers.ContentType?.MediaType;

        if (mediaType?.StartsWith("application/grpc", StringComparison.OrdinalIgnoreCase) == true)
        {
            return "grpc";
        }

        return "http";
    }

    private IReadOnlyDictionary<string, object?> CreateResourceProperties(HttpRequestMessage request, HttpResponseMessage? response, ActiveHttpResource resource, Exception? exception)
    {
        var elapsed = TimeSpan.FromSeconds((double)(Stopwatch.GetTimestamp() - resource.StartTimestamp) / Stopwatch.Frequency);
        var timing = HttpResourceTimingResolver.Resolve(client.Config, request, response, elapsed, exception, "System.Net.Http.Diagnostics");
        var properties = new Dictionary<string, object?>(timing.ToProperties())
        {
            [RumConstants.NetworkInstrumentation] = "System.Net.Http",
            [RumConstants.NetworkLibrary] = DetectNetworkLibrary(request, response),
            [RumConstants.TraceId] = resource.TraceId,
            [RumConstants.SpanId] = resource.SpanId
        };

        if (request.Version is not null)
        {
            properties[RumConstants.HttpRequestVersion] = request.Version.ToString();
        }

        if (response?.Version is not null)
        {
            properties[RumConstants.HttpResponseVersion] = response.Version.ToString();
            properties[RumConstants.ResourceHttpProtocol] = $"HTTP/{response.Version}";
        }

        if (request.VersionPolicy != HttpVersionPolicy.RequestVersionOrLower)
        {
            properties[RumConstants.HttpVersionPolicy] = request.VersionPolicy.ToString();
        }

        return properties;
    }

    private static string DetectNetworkLibrary(HttpRequestMessage request, HttpResponseMessage? response)
    {
        var userAgent = request.Headers.UserAgent.ToString();
        var mediaType = request.Content?.Headers.ContentType?.MediaType ??
                        response?.Content.Headers.ContentType?.MediaType;

        if (mediaType?.StartsWith("application/grpc", StringComparison.OrdinalIgnoreCase) == true ||
            userAgent.Contains("grpc", StringComparison.OrdinalIgnoreCase))
        {
            return "Grpc.Net.Client";
        }

        if (userAgent.Contains("RestSharp", StringComparison.OrdinalIgnoreCase))
        {
            return "RestSharp";
        }

        return "HttpClient";
    }

    internal sealed record ActiveHttpResource(
        object Owner, GuanceClient.ActiveResource Resource, string? TraceId, string? SpanId, long StartTimestamp);
}
