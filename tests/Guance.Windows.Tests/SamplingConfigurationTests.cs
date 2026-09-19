using System.Reflection;
using Xunit;

namespace Guance.Windows.Tests;

public sealed class SamplingConfigurationTests
{
    public static TheoryData<float> ValidPercentages => new()
    {
        0f,
        0.1f,
        1f,
        20f,
        99.9f,
        100f
    };

    public static TheoryData<float> InvalidPercentages => new()
    {
        float.NaN,
        float.NegativeInfinity,
        float.PositiveInfinity,
        -0.1f,
        100.1f
    };

    [Theory]
    [MemberData(nameof(ValidPercentages))]
    public void SamplingRates_AcceptPercentagesIncludingDecimals(float value)
    {
        var config = CreateConfig(
            sessionSamplingRate: value,
            sessionOnErrorSamplingRate: value,
            logSamplingRate: value,
            traceSamplingRate: value,
            sessionReplaySamplingRate: value,
            sessionReplayOnErrorSamplingRate: value);

        config.Validate();

        Assert.Equal(value, config.SessionSamplingRate);
        Assert.Equal(value, config.SessionOnErrorSamplingRate);
        Assert.Equal(value, config.Logging.SamplingRate);
        Assert.Equal(value, config.Trace.SamplingRate);
        Assert.Equal(value, config.SessionReplay.SamplingRate);
        Assert.Equal(value, config.SessionReplay.OnErrorSamplingRate);
    }

    [Theory]
    [MemberData(nameof(InvalidPercentages))]
    public void SamplingRates_RejectNonFiniteAndOutOfRangePercentages(float value)
    {
        var configurations = new[]
        {
            CreateConfig(sessionSamplingRate: value),
            CreateConfig(sessionOnErrorSamplingRate: value),
            CreateConfig(logSamplingRate: value),
            CreateConfig(traceSamplingRate: value),
            CreateConfig(sessionReplaySamplingRate: value),
            CreateConfig(sessionReplayOnErrorSamplingRate: value)
        };

        foreach (var config in configurations)
        {
            Assert.Throws<InvalidOperationException>(config.Validate);
        }
    }

    [Fact]
    public void NewSamplingRates_DefaultToDocumentedPercentages()
    {
        var config = new GuanceConfig();

        Assert.Equal(100f, config.SessionSamplingRate);
        Assert.Equal(0f, config.SessionOnErrorSamplingRate);
        Assert.Equal(100f, config.Logging.SamplingRate);
        Assert.Equal(100f, config.Trace.SamplingRate);
        Assert.Equal(100f, config.SessionReplay.SamplingRate);
        Assert.Equal(0f, config.SessionReplay.OnErrorSamplingRate);
    }

    [Fact]
    public void LegacyRates_RemainInZeroToOneUnitsAndFeedNewGetters()
    {
#pragma warning disable CS0618
        var config = new GuanceConfig
        {
            SampleRate = 0.2,
            SessionErrorSampleRate = 0.3,
            Logging = new LogConfig { SampleRate = 0.4 },
            Trace = new TraceConfig { SampleRate = 0.5 },
            SessionReplay = new RumSessionReplayConfig
            {
                SampleRate = 0.6,
                OnErrorSampleRate = 0.7
            }
        };
#pragma warning restore CS0618

        Assert.Equal(20f, config.SessionSamplingRate);
        Assert.Equal(30f, config.SessionOnErrorSamplingRate);
        Assert.Equal(40f, config.Logging.SamplingRate);
        Assert.Equal(50f, config.Trace.SamplingRate);
        Assert.Equal(60f, config.SessionReplay.SamplingRate);
        Assert.Equal(70f, config.SessionReplay.OnErrorSamplingRate);
    }

    [Fact]
    public void ExplicitNewRate_WinsOverLegacyRateRegardlessOfAssignmentOrder()
    {
#pragma warning disable CS0618
        var newThenLegacy = new GuanceConfig
        {
            SessionSamplingRate = 0f,
            SampleRate = 1.0
        };
        var legacyThenNew = new GuanceConfig
        {
            SampleRate = 0.0,
            SessionSamplingRate = 100f
        };
#pragma warning restore CS0618

        Assert.False(new SamplingController(newThenLegacy).SessionSampled);
        Assert.True(new SamplingController(legacyThenNew).SessionSampled);
    }

    [Fact]
    public void LegacyProperties_AreDeprecatedWithoutChangingTheirTypes()
    {
        AssertDeprecatedDoubleProperty(typeof(GuanceConfig), "SampleRate");
        AssertDeprecatedDoubleProperty(typeof(GuanceConfig), "SessionErrorSampleRate");
        AssertDeprecatedDoubleProperty(typeof(LogConfig), "SampleRate");
        AssertDeprecatedDoubleProperty(typeof(TraceConfig), "SampleRate");
        AssertDeprecatedDoubleProperty(typeof(RumSessionReplayConfig), "SampleRate");
        AssertDeprecatedDoubleProperty(typeof(RumSessionReplayConfig), "OnErrorSampleRate");
    }

    [Fact]
    public void NewSamplingProperties_UseFloat()
    {
        Assert.Equal(typeof(float), typeof(GuanceConfig).GetProperty("SessionSamplingRate")!.PropertyType);
        Assert.Equal(typeof(float), typeof(GuanceConfig).GetProperty("SessionOnErrorSamplingRate")!.PropertyType);
        Assert.Equal(typeof(float), typeof(LogConfig).GetProperty("SamplingRate")!.PropertyType);
        Assert.Equal(typeof(float), typeof(TraceConfig).GetProperty("SamplingRate")!.PropertyType);
        Assert.Equal(typeof(float), typeof(RumSessionReplayConfig).GetProperty("SamplingRate")!.PropertyType);
        Assert.Equal(typeof(float), typeof(RumSessionReplayConfig).GetProperty("OnErrorSamplingRate")!.PropertyType);
    }

    [Fact]
    public void InvalidNewRate_DoesNotFallBackToLegacyRate()
    {
#pragma warning disable CS0618
        var config = new GuanceConfig
        {
            SampleRate = 0.5,
            SessionSamplingRate = float.NaN
        };
#pragma warning restore CS0618

        Assert.Throws<InvalidOperationException>(config.Validate);
    }

    [Fact]
    public void PercentageRates_ResolveToInternalProbabilitiesExactlyOnce()
    {
        var config = CreateConfig(
            sessionSamplingRate: 0.1f,
            sessionOnErrorSamplingRate: 1f,
            logSamplingRate: 20f,
            traceSamplingRate: 99.9f,
            sessionReplaySamplingRate: 50f,
            sessionReplayOnErrorSamplingRate: 100f);

        Assert.Equal(0.001, config.ResolvedSessionSamplingRate, 9);
        Assert.Equal(0.01, config.ResolvedSessionOnErrorSamplingRate, 9);
        Assert.Equal(0.2, config.Logging.ResolvedSamplingRate, 9);
        Assert.Equal(0.999, config.Trace.ResolvedSamplingRate, 6);
        Assert.Equal(0.5, config.SessionReplay.ResolvedSamplingRate, 9);
        Assert.Equal(1.0, config.SessionReplay.ResolvedOnErrorSamplingRate, 9);
    }

    private static GuanceConfig CreateConfig(
        float? sessionSamplingRate = null,
        float? sessionOnErrorSamplingRate = null,
        float? logSamplingRate = null,
        float? traceSamplingRate = null,
        float? sessionReplaySamplingRate = null,
        float? sessionReplayOnErrorSamplingRate = null)
    {
        var config = new GuanceConfig
        {
            DatakitUrl = "http://127.0.0.1:9529",
            RumAppId = "app"
        };

        return new GuanceConfig
        {
            DatakitUrl = config.DatakitUrl,
            RumAppId = config.RumAppId,
            SessionSamplingRate = sessionSamplingRate ?? config.SessionSamplingRate,
            SessionOnErrorSamplingRate = sessionOnErrorSamplingRate ?? config.SessionOnErrorSamplingRate,
            Logging = new LogConfig
            {
                SamplingRate = logSamplingRate ?? config.Logging.SamplingRate
            },
            Trace = new TraceConfig
            {
                SamplingRate = traceSamplingRate ?? config.Trace.SamplingRate
            },
            SessionReplay = new RumSessionReplayConfig
            {
                SamplingRate = sessionReplaySamplingRate ?? config.SessionReplay.SamplingRate,
                OnErrorSamplingRate = sessionReplayOnErrorSamplingRate ?? config.SessionReplay.OnErrorSamplingRate
            }
        };
    }

    private static void AssertDeprecatedDoubleProperty(Type type, string propertyName)
    {
        var property = type.GetProperty(propertyName, BindingFlags.Instance | BindingFlags.Public);

        Assert.NotNull(property);
        Assert.Equal(typeof(double), property!.PropertyType);
        Assert.NotNull(property.GetCustomAttribute<ObsoleteAttribute>());
    }
}
