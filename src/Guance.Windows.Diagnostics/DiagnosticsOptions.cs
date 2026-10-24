namespace Guance.Windows.Diagnostics;

/// <summary>Local diagnostic limits, independent of business SDK configuration.</summary>
public sealed class DiagnosticsOptions
{
    /// <summary>Maximum session storage including reserved atomic checkpoints. Default: 20 MiB.</summary>
    public long SessionBytes { get; init; } = 20 * 1024 * 1024;
    /// <summary>Maximum retained process-directory storage. Default: 100 MiB.</summary>
    public long TotalBytes { get; init; } = 100 * 1024 * 1024;
    /// <summary>Retention of ended sessions. Default: seven days.</summary>
    public TimeSpan Retention { get; init; } = TimeSpan.FromDays(7);
    /// <summary>Maximum pending detail records; aggregation continues when full.</summary>
    public int QueueCapacity { get; init; } = 1024;
}

/// <summary>Bounded workload phase vocabulary; no phase operation changes SDK uploads.</summary>
public enum DiagnosticsPhase
{
    /// <summary>Initialization and setup.</summary>
    Prepare,
    /// <summary>Warmup before measurement.</summary>
    Warmup,
    /// <summary>The workload measurement interval.</summary>
    Measured,
    /// <summary>Explicitly caller-managed business upload tail.</summary>
    Drain,
    /// <summary>Finalization after the workload.</summary>
    Finalize
}
