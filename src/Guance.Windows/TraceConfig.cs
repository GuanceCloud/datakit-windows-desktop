using System.Net.Http;

namespace Guance.Windows;

/// <summary>
/// Configures HTTP trace-header propagation and optional RUM resource correlation.
/// </summary>
public sealed class TraceConfig
{
    private float? samplingRate;
    private double legacySampleRate = 1.0;

    /// <summary>Enables automatic trace-header injection. Disabled by default.</summary>
    public bool EnableAutoTrace { get; init; }

    /// <summary>Adds the generated trace and span identifiers to the matching RUM resource.</summary>
    public bool EnableLinkRumData { get; init; }

    /// <summary>Percentage of requests whose propagated sampling flag is enabled.</summary>
    public float SamplingRate
    {
        get => SamplingRateValue.ToPercentage(samplingRate, legacySampleRate);
        init => samplingRate = value;
    }

    /// <summary>Legacy fraction of requests whose propagated sampling flag is enabled.</summary>
    [Obsolete("Use SamplingRate, expressed as a percentage from 0 through 100.")]
    public double SampleRate
    {
        get => SamplingRateValue.ToProbability(samplingRate, legacySampleRate);
        init => legacySampleRate = value;
    }

    /// <summary>Propagation format. DDTrace matches the Android SDK default.</summary>
    public TraceType TraceType { get; init; } = TraceType.DdTrace;

    /// <summary>
    /// Optional allow-list callback. Return true only for destinations that may receive trace headers.
    /// </summary>
    public Func<Uri, bool>? ShouldTrace { get; init; }

    /// <summary>
    /// Optional custom provider. When set, it replaces the built-in header and identifier generation.
    /// </summary>
    public Func<HttpRequestMessage, TraceContext?>? ContextProvider { get; init; }

    internal double ResolvedSamplingRate =>
        SamplingRateValue.ToProbability(samplingRate, legacySampleRate);

    internal void ValidateSamplingRate()
    {
        if (!samplingRate.HasValue && legacySampleRate is < 0 or > 1)
        {
            throw new InvalidOperationException("Trace.SampleRate must be between 0 and 1.");
        }
        SamplingRateValue.ValidatePercentage(samplingRate, $"{nameof(TraceConfig)}.{nameof(SamplingRate)}");
    }
}
