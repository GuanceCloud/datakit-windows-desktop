using System.Runtime.CompilerServices;
using System.Diagnostics;
using System.Net.Http;
using System.Reflection;

namespace Guance.Windows;

internal sealed class HttpDiagnosticObserver : IObserver<DiagnosticListener>, IObserver<KeyValuePair<string, object?>>, IDisposable
{
    private readonly GuanceClient client;
    private readonly object gate = new();
    private readonly ConditionalWeakTable<HttpRequestMessage, ActiveHttpResource> resources = new();
    private volatile bool disposed;
    private readonly List<IDisposable> subscriptions = new();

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
            foreach (var entry in resources) client.CancelResource(entry.Value.ResourceId);
            resources.Clear();
        }
        foreach (var subscription in subscriptions) subscription.Dispose();
        subscriptions.Clear();
    }

    private bool TryTake(HttpRequestMessage request, out ActiveHttpResource resource)
    {
        lock (gate)
        {
            return resources.TryGetValue(request, out resource!) && resources.Remove(request);
        }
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
        lock (gate)
        {
            if (disposed || resources.TryGetValue(request, out _)) return;
            var resourceId = client.StartObservedResource(request.RequestUri?.ToString() ?? string.Empty, request.Method.Method);
            resources.Add(request, new ActiveHttpResource(
                resourceId,
                client.Config.Trace.EnableLinkRumData ? traceContext?.TraceId : null,
                client.Config.Trace.EnableLinkRumData ? traceContext?.SpanId : null,
                Stopwatch.GetTimestamp()));
        }
    }

    private void OnRequestStop(object? payload)
    {
        var request = GetProperty<HttpRequestMessage>(payload, "Request");
        if (request is null || !TryTake(request, out var resource))
        {
            return;
        }

        var response = GetProperty<HttpResponseMessage>(payload, "Response");
        client.StopResource(
            resource.ResourceId,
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
        if (request is null || ShouldSuppress(request) || !TryTake(request, out var resource))
        {
            return;
        }

        var exception = GetProperty<Exception>(payload, "Exception");
        client.StopResource(
            resource.ResourceId,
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

    private sealed record ActiveHttpResource(string ResourceId, string? TraceId, string? SpanId, long StartTimestamp);
}
