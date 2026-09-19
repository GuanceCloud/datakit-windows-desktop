namespace Guance.Windows;

internal static class SamplingRateValue
{
    public static float ToPercentage(float? configuredPercentage, double legacyRate)
    {
        return configuredPercentage ?? (float)(legacyRate * 100d);
    }

    public static double ToProbability(float? configuredPercentage, double legacyRate)
    {
        return configuredPercentage.HasValue
            ? configuredPercentage.Value / 100d
            : legacyRate;
    }

    public static void ValidatePercentage(float? value, string propertyName)
    {
        if (value.HasValue &&
            (!float.IsFinite(value.Value) || value.Value is < 0f or > 100f))
        {
            throw new InvalidOperationException($"{propertyName} must be finite and between 0 and 100.");
        }
    }
}
