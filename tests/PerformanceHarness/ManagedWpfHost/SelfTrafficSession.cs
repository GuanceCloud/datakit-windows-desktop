#if CANDIDATE_SDK
using Guance.Windows.Diagnostics;
#endif

namespace Guance.Windows.Performance.ManagedWpfHost;

// Opt-in validation of the public collector through the real host/SDK pipeline.
// Never manufactures attempt records or byte counters.
internal sealed class SelfTrafficSession : IDisposable
{
#if CANDIDATE_SDK
    private readonly WindowsDiagnostics? collector;
    private readonly string? session;
    private readonly string output;
    private bool exported;
    private static SelfTrafficSession? current;
#endif

    public SelfTrafficSession(string output)
    {
#if CANDIDATE_SDK
        this.output = output;
        if (Environment.GetEnvironmentVariable("GUANCE_PERF_SELF_TRAFFIC") != "1") return;
        collector = new WindowsDiagnostics(Path.Combine(output, "self-traffic-store"));
        session = collector.Start();
        collector.SetPhase(DiagnosticsPhase.Measured);
        current = this;
#endif
    }

    public static void MarkDrain()
    {
#if CANDIDATE_SDK
        current?.collector?.SetPhase(DiagnosticsPhase.Drain);
#endif
    }

    public void StopAndExport()
    {
#if CANDIDATE_SDK
        if (collector is null || exported) return;
        collector.Stop();
        collector.ExportSession(session!, Path.Combine(output, "self-traffic-export"));
        exported = true;
#endif
    }

    public void Dispose()
    {
#if CANDIDATE_SDK
        try { StopAndExport(); }
        finally { current = null; collector?.Dispose(); }
#endif
    }
}
