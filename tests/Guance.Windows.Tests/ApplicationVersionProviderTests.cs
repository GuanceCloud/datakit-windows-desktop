using System.Reflection;
using Xunit;

namespace Guance.Windows.Tests;

public sealed class ApplicationVersionProviderTests
{
    [Fact]
    public void Config_DefaultsToDetectedApplicationVersion()
    {
        var config = new GuanceConfig();

        Assert.Equal(ApplicationVersionProvider.Current, config.Version);
        Assert.False(string.IsNullOrWhiteSpace(config.Version));
    }

    [Fact]
    public void Detect_PrefersEntryAssemblyInformationalVersion()
    {
        var assembly = typeof(ApplicationVersionProviderTests).Assembly;
        var expected = assembly
            .GetCustomAttribute<AssemblyInformationalVersionAttribute>()!
            .InformationalVersion;

        Assert.Equal(expected, ApplicationVersionProvider.Detect(assembly));
    }

    [Fact]
    public void Config_ExplicitVersionOverridesDetectedVersion()
    {
        var config = new GuanceConfig { Version = "2.3.4" };

        Assert.Equal("2.3.4", config.Version);
    }

    [Fact]
    public void Detect_FallsBackWhenNoVersionMetadataIsAvailable()
    {
        Assert.Equal("unknown", ApplicationVersionProvider.Detect(null));
    }
}
