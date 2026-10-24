using System.Text.Json;

namespace Guance.Windows.Performance.ManagedWpfHost;

internal sealed record LoadProfile(
    int SchemaVersion,
    string Name,
    string Calibration,
    int UiNodeCount,
    int FieldCount,
    int FieldValueLength,
    IReadOnlyList<LoadPhase> Phases)
{
    public static LoadProfile Load(string path)
    {
        var profile = JsonSerializer.Deserialize<LoadProfile>(
            File.ReadAllText(path),
            new JsonSerializerOptions { PropertyNameCaseInsensitive = true })
            ?? throw new InvalidDataException("The workload profile is empty.");
        profile.Validate();
        return profile;
    }

    private void Validate()
    {
        if (SchemaVersion != 1)
        {
            throw new InvalidDataException($"Unsupported workload schema version: {SchemaVersion}.");
        }

        if (string.IsNullOrWhiteSpace(Name) || string.IsNullOrWhiteSpace(Calibration))
        {
            throw new InvalidDataException("The workload profile name and calibration are required.");
        }

        if (UiNodeCount <= 0 || FieldCount < 0 || FieldValueLength < 0 || Phases.Count == 0)
        {
            throw new InvalidDataException("The workload profile contains invalid sizes or no phases.");
        }

        foreach (var phase in Phases)
        {
            phase.Validate();
        }
    }
}

internal sealed record LoadPhase(
    string Name,
    double DurationSeconds,
    int IntakeStatusCode,
    double ActionsPerSecond,
    double LogsPerSecond,
    double ResourcesPerSecond,
    double UiMutationsPerSecond,
    double ErrorsPerSecond,
    double LongTasksPerSecond)
{
    public void Validate()
    {
        if (string.IsNullOrWhiteSpace(Name) || DurationSeconds <= 0 ||
            IntakeStatusCode is < 100 or > 599 ||
            ActionsPerSecond < 0 || LogsPerSecond < 0 || ResourcesPerSecond < 0 ||
            UiMutationsPerSecond < 0 || ErrorsPerSecond < 0 || LongTasksPerSecond < 0)
        {
            throw new InvalidDataException($"Invalid workload phase: {Name}.");
        }
    }
}

internal sealed class RateAccumulator
{
    private double remainder;

    public int Take(double ratePerSecond, double elapsedSeconds)
    {
        remainder += ratePerSecond * elapsedSeconds;
        var count = (int)Math.Floor(remainder);
        remainder -= count;
        return count;
    }
}
