using System.IO;
using System.Globalization;
using System.Security.Cryptography;
using System.Text;

namespace Guance.Windows.Queue;

internal static class CachePath
{
    public static string GetRoot(GuanceConfig config)
        => Path.Combine(GetBaseRoot(config), "managed-v2", GetScope(config));

    internal static string GetScope(GuanceConfig config)
    {
        var dataway = !string.IsNullOrWhiteSpace(config.DatawayUrl);
        var values = new[] { config.RumAppId, dataway ? "dataway" : "datakit",
            dataway ? config.DatawayUrl : config.DatakitUrl, dataway ? config.ClientToken : null };
        using var bytes = new MemoryStream();
        foreach (var value in values)
        {
            var encoded = Encoding.UTF8.GetBytes(value ?? string.Empty);
            bytes.Write(Encoding.ASCII.GetBytes(encoded.Length.ToString(CultureInfo.InvariantCulture) + ":"));
            bytes.Write(encoded);
        }
        return Convert.ToHexString(SHA256.HashData(bytes.ToArray())).ToLowerInvariant();
    }

    // Identity files retain their existing app-scoped location across upgrades.
    internal static string GetBaseRoot(GuanceConfig config)
    {
        if (!string.IsNullOrWhiteSpace(config.CacheDirectory))
        {
            return Path.GetFullPath(config.CacheDirectory);
        }

        var root = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        if (string.IsNullOrWhiteSpace(root))
        {
            root = Path.Combine(Path.GetTempPath(), "Guance");
        }

        return Path.Combine(root, "Guance", "Rum");
    }
}
