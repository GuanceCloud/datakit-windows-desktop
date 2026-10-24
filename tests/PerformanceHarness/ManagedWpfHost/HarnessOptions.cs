using System.Globalization;

namespace Guance.Windows.Performance.ManagedWpfHost;

internal sealed record HarnessOptions(
    string RunId,
    string OutputDirectory,
    string ProfilePath,
    Uri IntakeUrl,
    Uri WorkloadUrl,
    double DurationScale,
    bool Headless,
    bool SkipWebView,
    long CacheMaxBytes,
    bool SkipIntakeControl,
    bool SkipFinalFlush,
    TimeSpan HttpTimeout,
    TimeSpan FlushTimeout,
    string RumAppId,
    string ServiceName,
    string DeploymentEnvironment,
    string ApplicationVersion)
{
    public static HarnessOptions Parse(string[] args)
    {
        var values = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var switches = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        for (var index = 0; index < args.Length; index++)
        {
            var argument = args[index];
            if (!argument.StartsWith("--", StringComparison.Ordinal))
            {
                continue;
            }

            var name = argument[2..];
            if (index + 1 < args.Length && !args[index + 1].StartsWith("--", StringComparison.Ordinal))
            {
                values[name] = args[++index];
            }
            else
            {
                switches.Add(name);
            }
        }

        var runId = Required(values, "run-id");
        var output = Path.GetFullPath(Required(values, "output"));
        var profile = Path.GetFullPath(Required(values, "profile"));
        if (!File.Exists(profile))
        {
            throw new FileNotFoundException("The workload profile does not exist.", profile);
        }

        if (!Uri.TryCreate(Required(values, "intake-url"), UriKind.Absolute, out var intake) ||
            intake.Scheme is not ("http" or "https"))
        {
            throw new ArgumentException("--intake-url must be an absolute HTTP or HTTPS URL.");
        }
        var workload = intake;
        if (values.TryGetValue("workload-url", out var rawWorkload) &&
            (!Uri.TryCreate(rawWorkload, UriKind.Absolute, out workload) ||
             workload.Scheme is not ("http" or "https")))
        {
            throw new ArgumentException("--workload-url must be an absolute HTTP or HTTPS URL.");
        }

        var durationScale = values.TryGetValue("duration-scale", out var rawScale)
            ? double.Parse(rawScale, NumberStyles.Float, CultureInfo.InvariantCulture)
            : 1.0;
        if (durationScale is <= 0 or > 10)
        {
            throw new ArgumentOutOfRangeException(nameof(durationScale), "Duration scale must be greater than 0 and no more than 10.");
        }

        var cacheMaxBytes = values.TryGetValue("cache-max-bytes", out var rawCache)
            ? long.Parse(rawCache, NumberStyles.Integer, CultureInfo.InvariantCulture)
            : 128L * 1024 * 1024;
        var httpTimeoutMilliseconds = values.TryGetValue("http-timeout-ms", out var rawHttpTimeout)
            ? int.Parse(rawHttpTimeout, NumberStyles.Integer, CultureInfo.InvariantCulture)
            : 10_000;
        if (httpTimeoutMilliseconds is < 100 or > 300_000)
        {
            throw new ArgumentOutOfRangeException(
                nameof(httpTimeoutMilliseconds),
                "HTTP timeout must be between 100 and 300000 milliseconds.");
        }
        var flushTimeoutSeconds = values.TryGetValue("flush-timeout-seconds", out var rawFlushTimeout)
            ? int.Parse(rawFlushTimeout, NumberStyles.Integer, CultureInfo.InvariantCulture)
            : 60;
        if (flushTimeoutSeconds is < 10 or > 600)
        {
            throw new ArgumentOutOfRangeException(
                nameof(flushTimeoutSeconds),
                "Flush timeout must be between 10 and 600 seconds.");
        }

        return new HarnessOptions(
            runId,
            output,
            profile,
            intake,
            workload,
            durationScale,
            switches.Contains("headless"),
            switches.Contains("skip-webview"),
            cacheMaxBytes,
            switches.Contains("skip-intake-control"),
            switches.Contains("skip-final-flush"),
            TimeSpan.FromMilliseconds(httpTimeoutMilliseconds),
            TimeSpan.FromSeconds(flushTimeoutSeconds),
            EnvironmentValue("GUANCE_PERF_RUM_APP_ID", "windows-sdk-performance"),
            EnvironmentValue("GUANCE_PERF_SERVICE_NAME", "windows-sdk-performance"),
            EnvironmentValue("GUANCE_PERF_ENV", "pre"),
            EnvironmentValue("GUANCE_PERF_VERSION", runId));
    }

    private static string Required(IReadOnlyDictionary<string, string> values, string name)
    {
        if (!values.TryGetValue(name, out var value) || string.IsNullOrWhiteSpace(value))
        {
            throw new ArgumentException($"--{name} is required.");
        }

        return value;
    }

    private static string EnvironmentValue(string name, string fallback)
    {
        var value = Environment.GetEnvironmentVariable(name);
        return string.IsNullOrWhiteSpace(value) ? fallback : value;
    }
}
