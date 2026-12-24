using System.Text.Json;

namespace Guance.Windows.SessionReplay;

/// <summary>Versioned factory loaded by the core only when Replay is enabled.</summary>
public sealed class SessionReplayRuntimeFactory : ISessionReplayRuntimeFactory
{
    int ISessionReplayRuntimeFactory.ContractVersion => SessionReplayRuntimeLoader.ContractVersion;

    ISessionReplayRuntime ISessionReplayRuntimeFactory.Create(
        GuanceConfig config,
        ISessionReplayQueue? queue,
        ISessionReplayTransport? transport)
    {
        var ownedQueue = queue ?? new BatchFileSessionReplayQueue(config);
        SessionReplayTransport? createdTransport = null;
        try
        {
            return new SessionReplayRuntime(config, ownedQueue, transport ?? (createdTransport = new SessionReplayTransport(config)));
        }
        catch
        {
            try { createdTransport?.Dispose(); }
            finally
            {
                if (queue is null) ownedQueue.DisposeAsync().AsTask().GetAwaiter().GetResult();
            }
            throw;
        }
    }
}

internal sealed class SessionReplayRuntime : ISessionReplayRuntime, ISessionReplayQueueDiagnostics
{
    private readonly GuanceConfig config;
    private readonly SessionReplayPrivacyOverrides privacy = new();
    private readonly SessionReplayManager manager;

    internal SessionReplayRuntime(GuanceConfig config, ISessionReplayQueue queue, ISessionReplayTransport transport)
    {
        this.config = config;
        Queue = queue;
        Transport = transport;
        manager = new SessionReplayManager(config, queue, privacy);
    }

    public bool IsAvailable => true;
    public bool IsRecordingEnabled => manager.IsRecordingEnabled;
    public ISessionReplayQueue Queue { get; }
    public ISessionReplayTransport Transport { get; }
    public (int Records, int Writes) GetPendingState() => manager.GetPendingState();
    public bool HasReplay(string sessionId) => manager.HasReplay(sessionId);
    public void Start() => manager.Start();
    public void Stop() => manager.Stop();
    public void SetTextAndInputPrivacy(object element, SessionReplayTextAndInputPrivacy? value) => privacy.SetTextAndInputPrivacy(element, value);
    public void SetTouchPrivacy(object element, SessionReplayTouchPrivacy? value) => privacy.SetTouchPrivacy(element, value);
    public void SetImagePrivacy(object element, SessionReplayImagePrivacy? value) => privacy.SetImagePrivacy(element, value);
    public void SetHidden(object element, bool hidden) => privacy.SetHidden(element, hidden);

    public void CaptureFullSnapshot(object root, SessionReplayContext context)
    {
        if (!manager.IsRecordingEnabled) return;
        var node = SessionReplayTreeMapper.Map(root, privacy, config.SessionReplay);
        if (node is not null) manager.CaptureFullSnapshot(context, node);
    }

    public void CaptureClick(object? element, string target, double x, double y, SessionReplayContext context)
    {
        if (!manager.IsRecordingEnabled) return;
        if (element is not null)
        {
            var resolved = privacy.Resolve(element, SessionReplayPrivacyOverrides.FromConfig(config.SessionReplay), config.SessionReplay);
            if (resolved.TouchPrivacy == SessionReplayTouchPrivacy.Hide || resolved.Hidden)
            {
                manager.CaptureIncrementalEvent(context, "click", "hidden", 0, 0);
                return;
            }
        }
        manager.CaptureIncrementalEvent(context, "click", target, x, y);
    }

    public void CaptureIncrementalEvent(SessionReplayContext context, string eventType, string target, double x, double y, string? value = null) =>
        manager.CaptureIncrementalEvent(context, eventType, target, x, y, value);
    public void CaptureResizeEvent(SessionReplayContext context, string target, double width, double height) =>
        manager.CaptureResizeEvent(context, target, width, height);
    public void CaptureWebViewRecord(SessionReplayContext context, string slotId, JsonElement record) =>
        manager.CaptureWebViewRecord(context, slotId, record);
    public void CaptureViewEnd(SessionReplayContext context) => manager.CaptureViewEnd(context);
    public void NotifyError(SessionReplayContext context) => manager.NotifyError(context);
    public Task FlushPendingRecordsAsync(CancellationToken cancellationToken) => manager.FlushPendingRecordsAsync(cancellationToken);
    public string? TryGetDebugPayload(string contentType, byte[] body) =>
        SessionReplaySegmentBuilder.TryGetDebugPayload(contentType, body);
    public void ForgetDebugPayload(string contentType) => SessionReplaySegmentBuilder.ForgetDebugPayload(contentType);

    public async ValueTask DisposeAsync()
    {
        try
        {
            await manager.DisposeAsync().ConfigureAwait(false);
        }
        finally
        {
            try { Transport.Dispose(); }
            finally { await Queue.DisposeAsync().ConfigureAwait(false); }
        }
    }
}
