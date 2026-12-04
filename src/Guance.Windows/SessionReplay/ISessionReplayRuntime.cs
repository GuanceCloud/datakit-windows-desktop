using System.IO;
using System.Reflection;
using System.Text.Json;

namespace Guance.Windows.SessionReplay;

// This is the small, versioned bridge retained by the base package. The implementation
// lives in Guance.Windows.SessionReplay and is only loaded for enabled clients.
internal interface ISessionReplayRuntime : IAsyncDisposable
{
    bool IsAvailable { get; }
    bool IsRecordingEnabled { get; }
    ISessionReplayQueue? Queue { get; }
    ISessionReplayTransport? Transport { get; }
    bool HasReplay(string sessionId);
    void Start();
    void Stop();
    void SetTextAndInputPrivacy(object element, SessionReplayTextAndInputPrivacy? privacy);
    void SetTouchPrivacy(object element, SessionReplayTouchPrivacy? privacy);
    void SetImagePrivacy(object element, SessionReplayImagePrivacy? privacy);
    void SetHidden(object element, bool hidden);
    void CaptureFullSnapshot(object root, SessionReplayContext context);
    void CaptureClick(object? element, string target, double x, double y, SessionReplayContext context);
    void CaptureIncrementalEvent(SessionReplayContext context, string eventType, string target, double x, double y, string? value = null);
    void CaptureResizeEvent(SessionReplayContext context, string target, double width, double height);
    void CaptureWebViewRecord(SessionReplayContext context, string slotId, JsonElement record);
    void CaptureViewEnd(SessionReplayContext context);
    void NotifyError(SessionReplayContext context);
    Task FlushPendingRecordsAsync(CancellationToken cancellationToken);
    string? TryGetDebugPayload(string contentType, byte[] body);
    void ForgetDebugPayload(string contentType) { }
}

// Optional extension keeps the existing runtime factory contract compatible.
internal interface ISessionReplayQueueDiagnostics
{
    (int Records, int Writes) GetPendingState();
}

internal interface ISessionReplayRuntimeFactory
{
    int ContractVersion { get; }
    ISessionReplayRuntime Create(GuanceConfig config, ISessionReplayQueue? queue, ISessionReplayTransport? transport);
}

internal static class SessionReplayRuntimeLoader
{
    internal const int ContractVersion = 1;
    private const string AssemblyName = "Guance.Windows.SessionReplay";
    private const string FactoryName = "Guance.Windows.SessionReplay.SessionReplayRuntimeFactory";

    internal static ISessionReplayRuntime Load(
        GuanceConfig config,
        ISessionReplayQueue? queue,
        ISessionReplayTransport? transport,
        out string? diagnostic)
    {
        diagnostic = null;
        if (!config.SessionReplay.Enabled)
        {
            return DisabledSessionReplayRuntime.Instance;
        }

        try
        {
            var assembly = Assembly.Load(new AssemblyName(AssemblyName));
            var coreAssembly = typeof(GuanceClient).Assembly;
            var coreVersion = coreAssembly.GetName().Version;
            var corePackageVersion = PackageVersion(coreAssembly);
            var replayPackageVersion = PackageVersion(assembly);
            if (assembly.GetName().Version != coreVersion ||
                !string.Equals(corePackageVersion, replayPackageVersion, StringComparison.Ordinal))
            {
                diagnostic = $"Session Replay package version mismatch: core {corePackageVersion}, component {replayPackageVersion}.";
                return DisabledSessionReplayRuntime.Instance;
            }

            var type = assembly.GetType(FactoryName, throwOnError: true)!;
            if (Activator.CreateInstance(type) is not ISessionReplayRuntimeFactory factory ||
                factory.ContractVersion != ContractVersion)
            {
                diagnostic = "Session Replay package has an incompatible bridge contract.";
                return DisabledSessionReplayRuntime.Instance;
            }

            return factory.Create(config, queue, transport);
        }
        catch (FileNotFoundException)
        {
            diagnostic = "Session Replay is enabled but the Guance.Windows.SessionReplay package is missing.";
        }
        catch (Exception exception)
        {
            diagnostic = $"Session Replay component could not be loaded: {exception.GetBaseException().Message}";
        }

        return DisabledSessionReplayRuntime.Instance;
    }

    private static string PackageVersion(Assembly assembly)
    {
        var informationalVersion = assembly
            .GetCustomAttribute<AssemblyInformationalVersionAttribute>()?
            .InformationalVersion;
        return (informationalVersion ?? assembly.GetName().Version?.ToString() ?? string.Empty)
            .Split('+')[0];
    }
}

internal sealed class DisabledSessionReplayRuntime : ISessionReplayRuntime
{
    internal static readonly DisabledSessionReplayRuntime Instance = new();
    private DisabledSessionReplayRuntime() { }
    public bool IsAvailable => false;
    public bool IsRecordingEnabled => false;
    public ISessionReplayQueue? Queue => null;
    public ISessionReplayTransport? Transport => null;
    public bool HasReplay(string sessionId) => false;
    public void Start() { }
    public void Stop() { }
    public void SetTextAndInputPrivacy(object element, SessionReplayTextAndInputPrivacy? privacy) { }
    public void SetTouchPrivacy(object element, SessionReplayTouchPrivacy? privacy) { }
    public void SetImagePrivacy(object element, SessionReplayImagePrivacy? privacy) { }
    public void SetHidden(object element, bool hidden) { }
    public void CaptureFullSnapshot(object root, SessionReplayContext context) { }
    public void CaptureClick(object? element, string target, double x, double y, SessionReplayContext context) { }
    public void CaptureIncrementalEvent(SessionReplayContext context, string eventType, string target, double x, double y, string? value = null) { }
    public void CaptureResizeEvent(SessionReplayContext context, string target, double width, double height) { }
    public void CaptureWebViewRecord(SessionReplayContext context, string slotId, JsonElement record) { }
    public void CaptureViewEnd(SessionReplayContext context) { }
    public void NotifyError(SessionReplayContext context) { }
    public Task FlushPendingRecordsAsync(CancellationToken cancellationToken) => Task.CompletedTask;
    public string? TryGetDebugPayload(string contentType, byte[] body) => null;
    public ValueTask DisposeAsync() => ValueTask.CompletedTask;
}
