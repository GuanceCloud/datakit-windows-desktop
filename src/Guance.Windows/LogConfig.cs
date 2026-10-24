namespace Guance.Windows;

/// <summary>Configures custom log collection and RUM correlation.</summary>
public sealed class LogConfig
{
    private float? samplingRate;
    private double legacySampleRate = 1.0;

    /// <summary>Enables custom log collection.</summary>
    public bool EnableCustomLog { get; init; }
    /// <summary>Includes the active RUM session, view, and action context on logs.</summary>
    public bool EnableLinkRumData { get; init; }
    /// <summary>Gets the log sampling percentage in the inclusive range 0 through 100.</summary>
    public float SamplingRate
    {
        get => SamplingRateValue.ToPercentage(samplingRate, legacySampleRate);
        init => samplingRate = value;
    }
    /// <summary>Gets the legacy log sampling rate in the inclusive range 0 through 1.</summary>
    [Obsolete("Use SamplingRate, expressed as a percentage from 0 through 100.")]
    public double SampleRate
    {
        get => SamplingRateValue.ToProbability(samplingRate, legacySampleRate);
        init => legacySampleRate = value;
    }
    /// <summary>Gets an optional allow-list of accepted log levels.</summary>
    public IReadOnlyCollection<LogStatus>? LevelFilters { get; init; }
    /// <summary>Gets tags attached to every accepted log.</summary>
    public IReadOnlyDictionary<string, object?> GlobalContext { get; init; } =
        new Dictionary<string, object?>();
    /// <summary>Gets the strategy used when the in-memory log queue reaches capacity.</summary>
    public LogDiscardStrategy DiscardStrategy { get; init; } = LogDiscardStrategy.DiscardNew;

    internal double ResolvedSamplingRate =>
        SamplingRateValue.ToProbability(samplingRate, legacySampleRate);

    internal void ValidateSamplingRate()
    {
        if (!samplingRate.HasValue && legacySampleRate is < 0 or > 1)
        {
            throw new InvalidOperationException("Logging.SampleRate must be between 0 and 1.");
        }
        SamplingRateValue.ValidatePercentage(samplingRate, $"{nameof(LogConfig)}.{nameof(SamplingRate)}");
    }
}
