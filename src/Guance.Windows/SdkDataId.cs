using System.Security.Cryptography;
using System.Text;

namespace Guance.Windows;

internal static class SdkDataId
{
    public static void Assign(ILineProtocolPoint point)
    {
        ArgumentNullException.ThrowIfNull(point);
        point.Tags[RumConstants.SdkDataId] = TryGetViewIdPrefix(point, out var viewIdPrefix)
            ? viewIdPrefix
            : Guid.NewGuid().ToString("N")[..16];
    }

    private static bool TryGetViewIdPrefix(ILineProtocolPoint point, out string prefix)
    {
        prefix = string.Empty;
        if (!string.Equals(point.Measurement, RumConstants.MeasurementView, StringComparison.Ordinal) ||
            !point.Tags.TryGetValue(RumConstants.ViewId, out var value) ||
            value is not string viewId ||
            viewId.Length < 16)
        {
            return false;
        }

        prefix = viewId[..16];
        return true;
    }

    public static string AddPackageId(string line, string packageId)
    {
        ArgumentNullException.ThrowIfNull(line);
        if (string.IsNullOrEmpty(packageId))
        {
            throw new ArgumentException("Package ID is required.", nameof(packageId));
        }

        const string marker = ",sdk_data_id=";
        var tagsEnd = FindUnescaped(line, ' ');
        var searchIndex = 0;
        while (true)
        {
            var markerIndex = line.IndexOf(marker, searchIndex, StringComparison.Ordinal);
            if (markerIndex < 0 || markerIndex >= tagsEnd)
            {
                return line;
            }

            if (!IsEscaped(line, markerIndex))
            {
                var valueIndex = markerIndex + marker.Length;
                return line.Insert(valueIndex, packageId + ".");
            }

            searchIndex = markerIndex + marker.Length;
        }
    }

    private static int FindUnescaped(string value, char character)
    {
        for (var index = 0; index < value.Length; index++)
        {
            if (value[index] == character && !IsEscaped(value, index))
            {
                return index;
            }
        }

        return value.Length;
    }

    private static bool IsEscaped(string value, int index)
    {
        var backslashCount = 0;
        for (var current = index - 1; current >= 0 && value[current] == '\\'; current--)
        {
            backslashCount++;
        }

        return backslashCount % 2 != 0;
    }
}

internal sealed class SdkDataIdPackageGenerator
{
    private const long MaxSequenceValue = 2_821_109_907_456L;
    private const string Base36Characters = "0123456789abcdefghijklmnopqrstuvwxyz";
    private const string Base62Characters = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    private const int RandomPartLength = 12;
    private long currentSequence;

    public string Create(int dataCount)
    {
        if (dataCount <= 0)
        {
            throw new ArgumentOutOfRangeException(nameof(dataCount));
        }

        var sequence = Interlocked.Read(ref currentSequence);
        return string.Join(
            ".",
            Encode(sequence, Base36Characters),
            Encode(Environment.ProcessId, Base62Characters),
            dataCount.ToString(System.Globalization.CultureInfo.InvariantCulture),
            CreateRandomPart());
    }

    public void Advance()
    {
        while (true)
        {
            var current = Interlocked.Read(ref currentSequence);
            var next = current >= MaxSequenceValue ? 0 : current + 1;
            if (Interlocked.CompareExchange(ref currentSequence, next, current) == current)
            {
                return;
            }
        }
    }

    private static string Encode(long value, string characters)
    {
        if (value == 0)
        {
            return "0";
        }

        var result = new StringBuilder();
        while (value > 0)
        {
            result.Insert(0, characters[(int)(value % characters.Length)]);
            value /= characters.Length;
        }

        return result.ToString();
    }

    private static string CreateRandomPart()
    {
        var result = new char[RandomPartLength];
        for (var index = 0; index < result.Length; index++)
        {
            result[index] = Base62Characters[RandomNumberGenerator.GetInt32(Base62Characters.Length)];
        }

        return new string(result);
    }
}
