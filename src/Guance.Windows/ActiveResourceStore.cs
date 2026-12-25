using System.Net.Http;
using System.Runtime;
using System.Runtime.CompilerServices;
using ActiveResource = Guance.Windows.GuanceClient.ActiveResource;
using ActiveHttpResource = Guance.Windows.HttpDiagnosticObserver.ActiveHttpResource;

namespace Guance.Windows;

internal readonly record struct ResourceStoreSnapshot(
    int ActiveResourceCount, int ActiveResourcePeakCount, long ResourceCapacityEvictionCount);

internal sealed class ActiveResourceStore
{
    private const int MaxActiveResources = 4096;
    private readonly object gate = new();
    private readonly LinkedList<Slot> order = new();
    private readonly Dictionary<string, LinkedListNode<Slot>> manual = new(StringComparer.Ordinal);
    private readonly Dictionary<RequestKey, LinkedListNode<Slot>> observed = new();
    private int lastCollection;
    private int peak;
    private long evictions;
    private long nextReport;
    private bool closed;

    private readonly record struct Slot(ActiveResource? Manual, Observation? Observed);

    // ConditionalWeakTable can reallocate a full table on every remove/add at 4096
    // live keys. Keep the same dependent lifetime, with reusable dictionary slots.
    private sealed class Observation : IDisposable
    {
        private DependentHandle handle;
        public readonly int Hash;

        public Observation(HttpRequestMessage request, ActiveHttpResource resource)
        {
            Hash = RuntimeHelpers.GetHashCode(request);
            handle = new DependentHandle(request, resource);
        }

        public HttpRequestMessage? Request => (HttpRequestMessage?)handle.Target;
        public ActiveHttpResource? Resource => (ActiveHttpResource?)handle.Dependent;

        public void Dispose()
        {
            handle.Dispose();
            GC.SuppressFinalize(this);
        }

        ~Observation() => handle.Dispose();
    }

    // Only a temporary lookup holds a strong reference. A stored key must also be
    // removable by identity after its request has been collected.
    private readonly struct RequestKey : IEquatable<RequestKey>
    {
        private readonly Observation? entry;
        private readonly HttpRequestMessage? lookup;
        public RequestKey(Observation entry) => this.entry = entry;
        public RequestKey(HttpRequestMessage request) => lookup = request;
        public override int GetHashCode() => entry?.Hash ?? RuntimeHelpers.GetHashCode(lookup!);
        public bool Equals(RequestKey other)
        {
            if (entry != null && entry == other.entry) return true;
            var request = lookup ?? entry?.Request;
            return request != null && ReferenceEquals(request, other.lookup ?? other.entry?.Request);
        }
        public override bool Equals(object? obj) => obj is RequestKey other && Equals(other);
    }

    public ResourceStoreSnapshot Snapshot()
    {
        lock (gate)
        {
            PruneCollectedRequests();
            return new(order.Count, peak, evictions);
        }
    }

    // Return a diagnostic only when due. Listener callbacks must run outside the lock.
    public ResourceStoreSnapshot? Add(ActiveResource resource)
    {
        lock (gate)
        {
            if (closed) return null;
            var report = MakeRoom();
            manual.Add(resource.Id, order.AddLast(new Slot(resource, null)));
            return report;
        }
    }

    public ResourceStoreSnapshot? Add(HttpRequestMessage request, HttpDiagnosticObserver owner, ActiveHttpResource resource)
    {
        lock (gate)
        {
            if (closed || owner.IsDisposed || observed.ContainsKey(new RequestKey(request))) return null;
            var report = MakeRoom();
            var entry = new Observation(request, resource);
            observed.Add(new RequestKey(entry), order.AddLast(new Slot(null, entry)));
            return report;
        }
    }

    public ActiveResource? Remove(string id)
    {
        lock (gate)
        {
            if (!manual.Remove(id, out var node)) return null;
            order.Remove(node);
            return node.Value.Manual;
        }
    }

    public ActiveHttpResource? Remove(HttpRequestMessage request, HttpDiagnosticObserver owner)
    {
        lock (gate)
        {
            if (owner.IsDisposed || !observed.TryGetValue(new RequestKey(request), out var node)) return null;
            var resource = node.Value.Observed!.Resource;
            if (resource?.Owner != owner.Identity) return null;
            RemoveObservation(node);
            return resource;
        }
    }

    public void CancelObserved(HttpDiagnosticObserver owner)
    {
        lock (gate) PruneCollectedRequests(owner.Identity);
    }

    private void RemoveObservation(LinkedListNode<Slot> node)
    {
        var entry = node.Value.Observed!;
        observed.Remove(new RequestKey(entry));
        order.Remove(node);
        entry.Dispose();
    }

    public void Close()
    {
        lock (gate)
        {
            closed = true;
            manual.Clear();
            foreach (var node in observed.Values) node.Value.Observed!.Dispose();
            observed.Clear();
            order.Clear();
        }
    }

    private ResourceStoreSnapshot? MakeRoom()
    {
        PruneCollectedRequests();
        if (order.Count < MaxActiveResources)
        {
            peak = Math.Max(peak, order.Count + 1);
            return null;
        }

        var oldest = order.First!;
        if (oldest.Value.Manual is { } resource)
        {
            manual.Remove(resource.Id);
            order.RemoveFirst();
        }
        else
        {
            var collected = oldest.Value.Observed!.Resource is null;
            RemoveObservation(oldest);
            if (collected) return null;
        }

        evictions++;
        var now = Environment.TickCount64;
        if (now < nextReport) return null;
        nextReport = now + 60000;
        return new(MaxActiveResources, peak, evictions);
    }

    private void PruneCollectedRequests(object? cancelledOwner = null)
    {
        // A GC can free a slot anywhere in the list. Scan at most once per collection,
        // never on every overflow, and skip the scan entirely for manual-only traffic.
        if (observed.Count == 0) return;
        var collection = GC.CollectionCount(0);
        if (cancelledOwner == null && lastCollection == collection) return;
        lastCollection = collection;
        for (var node = order.First; node != null;)
        {
            var next = node.Next;
            if (node.Value.Observed is { } entry &&
                (entry.Resource is not { } resource || resource.Owner == cancelledOwner))
                RemoveObservation(node);
            node = next;
        }
    }
}
