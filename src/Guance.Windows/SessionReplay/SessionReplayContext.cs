namespace Guance.Windows.SessionReplay;

internal sealed record SessionReplayContext(
    string AppId,
    string SessionId,
    string? ViewId,
    string Service,
    string Env,
    string Version,
    string SdkName,
    string SdkVersion)
{
    internal SessionReplaySegmentSequence? SegmentSequence { get; init; }
}

internal sealed class SessionReplaySegmentSequence
{
    private int nextIndex;

    internal int TakeNext() => Interlocked.Increment(ref nextIndex) - 1;
}
