using System.Net.NetworkInformation;

namespace Guance.Windows;

internal interface INetworkStateProvider
{
    string CurrentNetworkType { get; }
}

internal interface INetworkTypeDetector
{
    string Detect();
}

internal interface INetworkChangeSource
{
    event EventHandler? NetworkAddressChanged;
    event EventHandler? NetworkAvailabilityChanged;
}

internal sealed class NetworkStateProvider : INetworkStateProvider, IDisposable
{
    private readonly INetworkTypeDetector detector;
    private readonly INetworkChangeSource changeSource;
    private readonly TimeSpan debounceInterval;
    private readonly System.Threading.Timer refreshTimer;
    private readonly object timerGate = new();
    private string currentNetworkType = "unknown";
    private int disposed;

    public NetworkStateProvider(
        INetworkTypeDetector detector,
        INetworkChangeSource changeSource,
        TimeSpan debounceInterval)
    {
        ArgumentNullException.ThrowIfNull(detector);
        ArgumentNullException.ThrowIfNull(changeSource);
        if (debounceInterval <= TimeSpan.Zero)
        {
            throw new ArgumentOutOfRangeException(nameof(debounceInterval));
        }

        this.detector = detector;
        this.changeSource = changeSource;
        this.debounceInterval = debounceInterval;
        refreshTimer = new System.Threading.Timer(
            static state => ((NetworkStateProvider)state!).Refresh(),
            this,
            Timeout.InfiniteTimeSpan,
            Timeout.InfiniteTimeSpan);

        changeSource.NetworkAddressChanged += OnNetworkChanged;
        changeSource.NetworkAvailabilityChanged += OnNetworkChanged;
        currentNetworkType = DetectOrFallback(currentNetworkType);
    }

    public string CurrentNetworkType => Volatile.Read(ref currentNetworkType);

    public void Dispose()
    {
        if (Interlocked.Exchange(ref disposed, 1) != 0)
        {
            return;
        }

        changeSource.NetworkAddressChanged -= OnNetworkChanged;
        changeSource.NetworkAvailabilityChanged -= OnNetworkChanged;
        lock (timerGate)
        {
            refreshTimer.Dispose();
        }
    }

    private void OnNetworkChanged(object? sender, EventArgs eventArgs)
    {
        if (Volatile.Read(ref disposed) != 0)
        {
            return;
        }

        lock (timerGate)
        {
            if (Volatile.Read(ref disposed) == 0)
            {
                refreshTimer.Change(debounceInterval, Timeout.InfiniteTimeSpan);
            }
        }
    }

    private void Refresh()
    {
        if (Volatile.Read(ref disposed) != 0)
        {
            return;
        }

        var detected = DetectOrFallback(CurrentNetworkType);
        Volatile.Write(ref currentNetworkType, detected);
    }

    private string DetectOrFallback(string fallback)
    {
        try
        {
            var detected = detector.Detect();
            return string.IsNullOrWhiteSpace(detected) ? fallback : detected;
        }
        catch (Exception)
        {
            return fallback;
        }
    }
}

internal sealed class NetworkInterfaceNetworkTypeDetector : INetworkTypeDetector
{
    public string Detect()
    {
        var interfaces = NetworkInterface.GetAllNetworkInterfaces()
            .Where(item => item.OperationalStatus == OperationalStatus.Up && item.NetworkInterfaceType != NetworkInterfaceType.Loopback)
            .Select(item => item.NetworkInterfaceType)
            .ToArray();

        if (interfaces.Contains(NetworkInterfaceType.Wireless80211))
        {
            return "wifi";
        }

        if (interfaces.Any(item => item is NetworkInterfaceType.Ethernet or NetworkInterfaceType.GigabitEthernet or NetworkInterfaceType.FastEthernetFx or NetworkInterfaceType.FastEthernetT))
        {
            return "ethernet";
        }

        if (interfaces.Contains(NetworkInterfaceType.Ppp))
        {
            return "mobile";
        }

        return NetworkInterface.GetIsNetworkAvailable() ? "unknown" : "none";
    }
}

internal sealed class WindowsNetworkChangeSource : INetworkChangeSource
{
    public WindowsNetworkChangeSource()
    {
        NetworkChange.NetworkAddressChanged += OnNetworkAddressChanged;
        try
        {
            NetworkChange.NetworkAvailabilityChanged += OnNetworkAvailabilityChanged;
        }
        catch
        {
            NetworkChange.NetworkAddressChanged -= OnNetworkAddressChanged;
            throw;
        }
    }

    public event EventHandler? NetworkAddressChanged;
    public event EventHandler? NetworkAvailabilityChanged;

    private void OnNetworkAddressChanged(object? sender, EventArgs eventArgs)
    {
        NetworkAddressChanged?.Invoke(this, EventArgs.Empty);
    }

    private void OnNetworkAvailabilityChanged(object? sender, NetworkAvailabilityEventArgs eventArgs)
    {
        NetworkAvailabilityChanged?.Invoke(this, EventArgs.Empty);
    }
}

internal sealed class NullNetworkChangeSource : INetworkChangeSource
{
    public static NullNetworkChangeSource Instance { get; } = new();

    private NullNetworkChangeSource()
    {
    }

    public event EventHandler? NetworkAddressChanged
    {
        add { }
        remove { }
    }

    public event EventHandler? NetworkAvailabilityChanged
    {
        add { }
        remove { }
    }
}

internal static class ProcessNetworkState
{
    // The provider and its Windows subscriptions intentionally live for the process lifetime.
    // GuanceClient instances only retain this shared reference and never own its disposal.
    private static readonly Lazy<INetworkStateProvider> SharedProvider = new(
        CreateProvider,
        LazyThreadSafetyMode.ExecutionAndPublication);

    public static INetworkStateProvider Shared => SharedProvider.Value;

    private static INetworkStateProvider CreateProvider()
    {
        INetworkChangeSource changeSource;
        try
        {
            changeSource = new WindowsNetworkChangeSource();
        }
        catch (Exception)
        {
            changeSource = NullNetworkChangeSource.Instance;
        }

        return new NetworkStateProvider(
            new NetworkInterfaceNetworkTypeDetector(),
            changeSource,
            TimeSpan.FromMilliseconds(750));
    }
}
