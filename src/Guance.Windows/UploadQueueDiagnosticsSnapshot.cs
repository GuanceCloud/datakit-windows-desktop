namespace Guance.Windows;

/// <summary>Observed pending SDK work; null Replay fields mean coverage is unavailable.</summary>
public sealed record UploadQueueDiagnosticsSnapshot(
    int RumPendingWriteCount,
    int LogPendingWriteCount,
    int? ReplayPendingRecordCount,
    int? ReplayPendingWriteCount,
    bool ReplayRecordingEnabled);
