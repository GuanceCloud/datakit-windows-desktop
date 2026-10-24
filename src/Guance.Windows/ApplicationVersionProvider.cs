using System.Diagnostics;
using System.Reflection;

namespace Guance.Windows;

internal static class ApplicationVersionProvider
{
    private const string UnknownVersion = "unknown";
    private static readonly Lazy<string> DetectedVersion = new(DetectCurrentApplicationVersion);

    internal static string Current => DetectedVersion.Value;

    internal static string Detect(Assembly? entryAssembly, string? processPath = null)
    {
        if (entryAssembly is not null)
        {
            var informationalVersion = entryAssembly
                .GetCustomAttribute<AssemblyInformationalVersionAttribute>()
                ?.InformationalVersion;
            if (!string.IsNullOrWhiteSpace(informationalVersion))
            {
                return informationalVersion;
            }

            var fileVersion = entryAssembly
                .GetCustomAttribute<AssemblyFileVersionAttribute>()
                ?.Version;
            if (!string.IsNullOrWhiteSpace(fileVersion))
            {
                return fileVersion;
            }

            var assemblyVersion = entryAssembly.GetName().Version?.ToString();
            if (!string.IsNullOrWhiteSpace(assemblyVersion))
            {
                return assemblyVersion;
            }
        }

        if (!string.IsNullOrWhiteSpace(processPath))
        {
            try
            {
                var productVersion = FileVersionInfo.GetVersionInfo(processPath).ProductVersion;
                if (!string.IsNullOrWhiteSpace(productVersion))
                {
                    return productVersion;
                }
            }
            catch (Exception)
            {
                // Version discovery must not prevent SDK initialization.
            }
        }

        return UnknownVersion;
    }

    private static string DetectCurrentApplicationVersion()
    {
        return Detect(Assembly.GetEntryAssembly(), Environment.ProcessPath);
    }
}
