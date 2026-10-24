using System.Collections.Concurrent;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Guance.Windows.Diagnostics;

/// <summary>
/// Optional local-only SDK traffic collector. Keep one manager per private process-role
/// directory. Management methods perform file IO and should run off the UI thread.
/// Collection starts only through <see cref="Start"/>; it never starts SDK uploads.
/// </summary>
public sealed class WindowsDiagnostics : IDisposable
{
    internal const long CheckpointReserve = 128 * 1024;
    private readonly object gate = new();
    private readonly string root;
    private readonly DiagnosticsOptions options;
    private readonly FileStream directoryLock;
    private Session? active;
    private bool disposed;

    /// <summary>Opens a dedicated directory, acquires its exclusive lock and recovers interrupted sessions.</summary>
    public WindowsDiagnostics(string processDirectory, DiagnosticsOptions? options = null)
    {
        this.options = options ?? new DiagnosticsOptions();
        if (this.options.SessionBytes < CheckpointReserve || this.options.TotalBytes < this.options.SessionBytes ||
            this.options.Retention <= TimeSpan.Zero || this.options.QueueCapacity < 1 || this.options.QueueCapacity > 65536)
            throw new ArgumentOutOfRangeException(nameof(options));
        root = Path.TrimEndingDirectorySeparator(Path.GetFullPath(processDirectory));
        if (root == Path.GetPathRoot(root)) throw new ArgumentException("Use a dedicated diagnostic directory, not a volume root.", nameof(processDirectory));
        RejectLinks(root);
        Directory.CreateDirectory(root);
        RejectLinks(root);
        var lockPath = Path.Combine(root, ".lock");
        RejectLinks(lockPath);
        directoryLock = new FileStream(lockPath, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None);
        try { Recover(); Prune(0); }
        catch { directoryLock.Dispose(); throw; }
    }

    /// <summary>Starts a new process-wide observation session; rejects concurrent collectors.</summary>
    public string Start()
    {
        lock (gate)
        {
            CheckOpen();
            if (active is not null) throw new InvalidOperationException("A diagnostic session is already active.");
            Prune(options.SessionBytes);
            var id = Guid.NewGuid().ToString("D");
            var session = new Session(Path.Combine(root, id), id, options);
            if (!SdkTrafficBridge.TryAttach(session))
            {
                session.Abandon();
                DeleteDirectory(session.DirectoryPath);
                throw new InvalidOperationException("Another diagnostic collector is active in this process.");
            }
            active = session;
            try { session.StartWriter(); }
            catch
            {
                SdkTrafficBridge.Detach(session);
                session.Abandon();
                active = null;
                throw;
            }
            return id;
        }
    }

    /// <summary>Stops observation and drains only diagnostic records. In-flight uploads are not awaited or canceled.</summary>
    public JsonObject Stop()
    {
        lock (gate)
        {
            CheckOpen();
            var session = active ?? throw new InvalidOperationException("No diagnostic session is active.");
            SdkTrafficBridge.Detach(session);
            session.Stop();
            active = null;
            return session.Snapshot();
        }
    }

    /// <summary>Gets an independent snapshot of active collection or the idle/closed state.</summary>
    public JsonObject Status()
    {
        lock (gate) return active?.Snapshot() ?? new JsonObject { ["state"] = disposed ? "closed" : "idle" };
    }

    /// <summary>Changes the completion-attributed phase without flushing or waiting for SDK traffic.</summary>
    public void SetPhase(DiagnosticsPhase phase)
    {
        if (!Enum.IsDefined(typeof(DiagnosticsPhase), phase)) throw new ArgumentOutOfRangeException(nameof(phase));
        lock (gate)
        {
            CheckOpen();
            (active ?? throw new InvalidOperationException("No diagnostic session is active.")).SetPhase(phase);
        }
    }

    /// <summary>Lists independent summary snapshots in retention order without enabling collection.</summary>
    public IReadOnlyList<JsonObject> Sessions()
    {
        lock (gate)
        {
            CheckOpen();
            return Directories().Select(path => Summary(Path.GetFileName(path))).ToArray();
        }
    }

    /// <summary>Reads a current or historical session summary.</summary>
    public JsonObject Summary(string sessionId)
    {
        lock (gate)
        {
            CheckOpen();
            if (active?.Id == sessionId) return active.Snapshot();
            return ReadSummary(SessionDirectory(sessionId));
        }
    }

    /// <summary>Reads a bounded page by JSONL record offset (maximum 1000 records).</summary>
    public IReadOnlyList<JsonObject> Records(string sessionId, long offset = 0, int limit = 100)
    {
        if (offset < 0 || limit < 1 || limit > 1000) throw new ArgumentOutOfRangeException(nameof(limit));
        lock (gate)
        {
            CheckOpen();
            var path = Path.Combine(SessionDirectory(sessionId), "events.jsonl");
            RejectLinks(path);
            var result = new List<JsonObject>();
            if (!File.Exists(path)) return result;
            using var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
            using var reader = new StreamReader(stream, Encoding.UTF8);
            long index = 0;
            while (ReadBoundedLine(reader) is { } line && result.Count < limit)
            {
                if (index++ < offset) continue;
                try { if (JsonNode.Parse(line) is JsonObject row) result.Add(row); else break; }
                catch (JsonException) { break; } // A process interruption may leave an incomplete last record.
            }
            return result;
        }
    }

    /// <summary>Copies an ended session's JSON and JSONL to a new directory outside diagnostic storage.</summary>
    public void ExportSession(string sessionId, string destination)
    {
        lock (gate)
        {
            CheckOpen(); RequireInactive(sessionId);
            var source = SessionDirectory(sessionId);
            var target = Path.TrimEndingDirectorySeparator(Path.GetFullPath(destination));
            if (Within(target, root) || Within(root, target)) throw new IOException("Export must be outside diagnostic storage.");
            RejectLinks(target);
            if (Directory.Exists(target) || File.Exists(target)) throw new IOException("Export destination must be new.");
            Directory.CreateDirectory(target);
            foreach (var name in new[] { "summary.json", "events.jsonl" })
            {
                var path = Path.Combine(source, name);
                RejectLinks(path);
                File.Copy(path, Path.Combine(target, name), overwrite: false);
            }
        }
    }

    /// <summary>Deletes one ended diagnostic session, never SDK business storage or caller-owned exports.</summary>
    public void DeleteSession(string sessionId)
    {
        lock (gate) { CheckOpen(); RequireInactive(sessionId); DeleteDirectory(SessionDirectory(sessionId)); }
    }

    /// <summary>Removes expired or oldest ended sessions until directory limits are satisfied.</summary>
    public void Cleanup()
    {
        lock (gate) { CheckOpen(); Prune(0); }
    }

    /// <summary>Stops diagnostics if active and releases the directory lock. Does not dispose the business SDK.</summary>
    public void Dispose()
    {
        lock (gate)
        {
            if (disposed) return;
            try { if (active is not null) Stop(); }
            finally { directoryLock.Dispose(); disposed = true; }
        }
    }

    private void CheckOpen() { if (disposed) throw new ObjectDisposedException(nameof(WindowsDiagnostics)); }
    private void RequireInactive(string id) { if (active?.Id == id) throw new InvalidOperationException("Stop the session first."); }
    private string SessionDirectory(string id)
    {
        if (!Guid.TryParseExact(id, "D", out _)) throw new ArgumentException("Invalid session ID.", nameof(id));
        var path = Path.Combine(root, id);
        RejectLinks(path);
        if (!Directory.Exists(path)) throw new DirectoryNotFoundException("Unknown diagnostic session.");
        return path;
    }
    private IEnumerable<string> Directories() => Directory.EnumerateDirectories(root)
        .Where(path => Guid.TryParseExact(Path.GetFileName(path), "D", out _) &&
            (File.GetAttributes(path) & FileAttributes.ReparsePoint) == 0)
        .OrderBy(RetainedTimestamp).ToArray();
    private static long RetainedTimestamp(string path)
    {
        try { return ReadSummary(path)["updated_ms"]?.GetValue<long>() ?? new DateTimeOffset(Directory.GetLastWriteTimeUtc(path)).ToUnixTimeMilliseconds(); }
        catch (Exception ex) when (ex is IOException or JsonException or InvalidOperationException or UnauthorizedAccessException or FormatException or OverflowException)
        { return new DateTimeOffset(Directory.GetLastWriteTimeUtc(path)).ToUnixTimeMilliseconds(); }
    }
    private void Recover()
    {
        foreach (var path in Directories())
        {
            JsonObject summary;
            try { summary = ReadSummary(path); }
            catch (Exception ex) when (ex is IOException or JsonException or InvalidOperationException or FormatException or OverflowException)
            {
                summary = new JsonObject { ["schema_version"] = 1, ["session_id"] = Path.GetFileName(path),
                    ["state"] = "active", ["updated_ms"] = RetainedTimestamp(path), ["last_error"] = "checkpoint_unavailable" };
            }
            if (summary["state"]?.GetValue<string>() == "active")
            {
                summary["state"] = "interrupted"; summary["incomplete"] = true;
                WriteSummary(path, summary);
            }
        }
    }
    private void Prune(long reserve)
    {
        var directories = Directories().ToArray();
        var total = directories.Sum(DirectoryBytes);
        foreach (var path in directories)
        {
            if (active?.DirectoryPath == path) continue;
            if (DateTimeOffset.UtcNow.ToUnixTimeMilliseconds() - RetainedTimestamp(path) > options.Retention.TotalMilliseconds ||
                total > options.TotalBytes - reserve)
            {
                var size = DirectoryBytes(path);
                DeleteDirectory(path); total -= size;
            }
        }
        if (total > options.TotalBytes - reserve) throw new IOException("Diagnostic directory storage limit reached.");
    }
    private static long DirectoryBytes(string path)
    {
        RejectLinks(path);
        long total = 0;
        foreach (var file in Directory.EnumerateFileSystemEntries(path))
        {
            RejectLinks(file);
            if (Directory.Exists(file)) throw new IOException("Unexpected directory in diagnostic session.");
            total = checked(total + new FileInfo(file).Length);
        }
        return total;
    }
    private static void DeleteDirectory(string path)
    {
        // Validate the entire owned leaf before deleting anything; never traverse a junction.
        _ = DirectoryBytes(path);
        foreach (var file in Directory.EnumerateFiles(path)) File.Delete(file);
        Directory.Delete(path);
    }
    private static bool Within(string path, string ancestor) => path.Equals(ancestor, StringComparison.OrdinalIgnoreCase) ||
        path.StartsWith(ancestor + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase);
    private static void RejectLinks(string path)
    {
        for (string? current = path; current is not null; current = Path.GetDirectoryName(current))
            if ((File.Exists(current) || Directory.Exists(current)) && (File.GetAttributes(current) & FileAttributes.ReparsePoint) != 0)
                throw new IOException("Diagnostic storage and exports cannot traverse reparse points.");
    }
    private static JsonObject ReadSummary(string directory)
    {
        var path = Path.Combine(directory, "summary.json");
        RejectLinks(path);
        if (new FileInfo(path).Length > CheckpointReserve / 2) throw new IOException("Diagnostic summary is oversized.");
        var value = JsonNode.Parse(File.ReadAllText(path, Encoding.UTF8)) as JsonObject ?? throw new IOException("Invalid diagnostic summary.");
        if (value["schema_version"]?.GetValue<int>() != 1 || value["session_id"]?.GetValue<string>() != Path.GetFileName(directory) ||
            value["state"]?.GetValue<string>() is not ("active" or "stopped" or "interrupted"))
            throw new IOException("Invalid diagnostic summary identity or state.");
        return value;
    }
    private static void WriteSummary(string directory, JsonObject value)
    {
        var bytes = Encoding.UTF8.GetBytes(value.ToJsonString());
        if (bytes.Length > CheckpointReserve / 2) throw new IOException("Diagnostic summary exceeds its reserve.");
        var path = Path.Combine(directory, "summary.json");
        var temporary = path + ".tmp";
        RejectLinks(path); RejectLinks(temporary);
        File.WriteAllBytes(temporary, bytes);
        File.Move(temporary, path, overwrite: true);
    }
    private static string? ReadBoundedLine(StreamReader reader)
    {
        var text = new StringBuilder();
        while (reader.Read() is var c && c >= 0)
        {
            if (c == '\n') return text.ToString();
            if (text.Length >= 16384) throw new IOException("Diagnostic record is oversized.");
            text.Append((char)c);
        }
        return text.Length == 0 ? null : text.ToString();
    }

    private sealed class Session : ISdkTrafficObserver
    {
        private readonly object sync = new();
        private readonly DiagnosticsOptions options;
        private readonly BlockingCollection<JsonObject> queue;
        private readonly Dictionary<string, double> counters = new();
        private readonly Dictionary<DiagnosticsPhase, Dictionary<string, double>> phaseCounters = new();
        private readonly Dictionary<DiagnosticsPhase, double> phaseDurations = new();
        private readonly Thread writer;
        private readonly long started = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
        private readonly long startedTicks = Stopwatch.GetTimestamp();
        private long phaseStartedTicks = Stopwatch.GetTimestamp();
        private long stoppedTicks;
        private long stoppedMs;
        private DiagnosticsPhase phase = DiagnosticsPhase.Prepare;
        private string state = "active";
        private string? lastError;
        private long inFlight, omitted, records, detailBytes, ioFailures;
        private bool incomplete;
        private bool detailWriterFailed;
        internal string Id { get; }
        internal string DirectoryPath { get; }

        internal Session(string path, string id, DiagnosticsOptions options)
        {
            Id = id; DirectoryPath = path; this.options = options;
            queue = new BlockingCollection<JsonObject>(options.QueueCapacity);
            writer = new Thread(WriteLoop) { IsBackground = true, Name = "Guance local diagnostics" };
            Directory.CreateDirectory(path);
            using (File.Create(Path.Combine(path, "events.jsonl"))) { }
            WriteSummary(path, Snapshot());
        }
        internal void StartWriter() => writer.Start();
        internal void Abandon() { lock (sync) { state = "stopped"; stoppedTicks = Stopwatch.GetTimestamp(); stoppedMs = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds(); queue.CompleteAdding(); } }
        internal void Stop()
        {
            lock (sync)
            {
                ClosePhase(); state = "stopped"; stoppedTicks = Stopwatch.GetTimestamp(); stoppedMs = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds(); queue.CompleteAdding();
            }
            writer.Join();
        }
        internal void SetPhase(DiagnosticsPhase value)
        {
            lock (sync) { ClosePhase(); phase = value; }
        }
        private void ClosePhase()
        {
            var now = Stopwatch.GetTimestamp();
            phaseDurations[phase] = phaseDurations.GetValueOrDefault(phase) + Milliseconds(now - phaseStartedTicks);
            phaseStartedTicks = now;
        }
        public ISdkTrafficAttemptObserver? BeginAttempt(string channel)
        {
            lock (sync)
            {
                if (state != "active") return null;
                channel = channel is "rum" or "log" or "replay" ? channel : "other";
                var token = new Attempt(this, channel, phase);
                inFlight++;
                Add(channel + ".upload_start.observations", 1);
                Enqueue(new JsonObject { ["event_type"] = "upload_start", ["channel"] = channel, ["attempt_id"] = token.Id });
                return token;
            }
        }
        private void Complete(Attempt attempt, SdkTrafficAttemptResult result)
        {
            lock (sync)
            {
                if (state != "active") return;
                inFlight--;
                var prefix = attempt.Channel + ".upload_end.";
                var outcome = result.Outcome is "success" or "http_error" or "timeout" or "canceled" or "transport_error" ? result.Outcome : "transport_error";
                Add(prefix + "observations", 1);
                Add(prefix + (outcome == "success" ? "success" : "failure"), 1);
                Add(prefix + "outcome." + outcome, 1);
                if (result.EventCount is > 0)
                {
                    Add(prefix + "event_count.samples", 1);
                    if (outcome == "success") Add(prefix + "successful_events", result.EventCount.Value);
                }
                if (result.Retryable) Add(prefix + "retryable", 1);
                if (result.RetryOrdinal > 0) Add(prefix + "retried", 1);
                if (result.RequestBodyBytes is not null && !result.RequestBodyComplete)
                { Add(prefix + "request_body_bytes.partial_samples", 1); incomplete = true; }
                if (result.ResponseBodyBytes is not null && !result.ResponseBodyComplete)
                { Add(prefix + "response_body_bytes.partial_samples", 1); incomplete = true; }
                Measure(prefix + "request_body_bytes", result.RequestBodyBytes);
                Measure(prefix + "response_body_bytes", result.ResponseBodyBytes);
                Measure(prefix + "duration_ms", result.DurationNanoseconds / 1000000.0);
                var row = new JsonObject
                {
                    ["event_type"] = "upload_end", ["channel"] = attempt.Channel, ["attempt_id"] = attempt.Id,
                    ["started_phase"] = PhaseName(attempt.Phase), ["outcome"] = outcome,
                    ["http_status"] = result.HttpStatusCode, ["retryable"] = result.Retryable,
                    ["event_count"] = result.EventCount,
                    ["event_count_source"] = result.EventCount is > 0 ? "sdk_transport_batch" : "unavailable",
                    ["retry_ordinal"] = result.RetryOrdinal,
                    ["retry_ordinal_availability"] = result.RetryOrdinal is null ? "unavailable" : "sdk_stream_retry",
                    ["duration_ms"] = result.DurationNanoseconds / 1000000.0,
                    ["request_body_bytes"] = result.RequestBodyBytes, ["response_body_bytes"] = result.ResponseBodyBytes,
                    ["request_body_complete"] = result.RequestBodyComplete, ["response_body_complete"] = result.ResponseBodyComplete,
                    ["request_serializations"] = result.RequestSerializationCount,
                    ["byte_source"] = "application_stream",
                    ["byte_availability"] = new JsonObject
                    {
                        ["request"] = result.RequestBodyBytes is null ? "unavailable" : result.RequestBodyComplete ? "observed" : "partial",
                        ["response"] = result.ResponseBodyBytes is null ? "unavailable" : result.ResponseBodyComplete ? "observed" : "partial"
                    }
                };
                Enqueue(row);
            }
        }
        private void Add(string key, double value)
        {
            counters[key] = counters.GetValueOrDefault(key) + value;
            if (!phaseCounters.TryGetValue(phase, out var values)) phaseCounters[phase] = values = new();
            values[key] = values.GetValueOrDefault(key) + value;
        }
        private void Measure(string key, double? value)
        {
            if (value is not { } n || !double.IsFinite(n) || n < 0) return;
            Add(key, n); Add(key + ".samples", 1);
            counters[key + ".max"] = Math.Max(counters.GetValueOrDefault(key + ".max"), n);
            var phaseValues = phaseCounters[phase];
            phaseValues[key + ".max"] = Math.Max(phaseValues.GetValueOrDefault(key + ".max"), n);
        }
        private void Enqueue(JsonObject row)
        {
            row["schema_version"] = 1; row["session_id"] = Id;
            row["time_ms"] = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
            row["phase"] = PhaseName(phase);
            if (!queue.TryAdd(row)) { omitted++; incomplete = true; }
        }
        internal JsonObject Snapshot()
        {
            lock (sync)
            {
                var now = state == "active" ? Stopwatch.GetTimestamp() : stoppedTicks;
                var phases = new JsonObject();
                foreach (var item in Enum.GetValues<DiagnosticsPhase>())
                {
                    var duration = phaseDurations.GetValueOrDefault(item) + (state == "active" && item == phase ? Milliseconds(now - phaseStartedTicks) : 0);
                    phases[PhaseName(item)] = new JsonObject { ["duration_ms"] = duration,
                        ["counters"] = CounterJson(phaseCounters.GetValueOrDefault(item)) };
                }
                return new JsonObject
                {
                    ["schema_version"] = 1, ["session_id"] = Id, ["platform"] = "windows", ["implementation"] = "managed",
                    ["state"] = state, ["started_ms"] = started, ["updated_ms"] = state == "active" ? DateTimeOffset.UtcNow.ToUnixTimeMilliseconds() : stoppedMs,
                    ["duration_ms"] = Milliseconds(now - startedTicks), ["process_id"] = Environment.ProcessId,
                    ["process_scope"] = "caller_process_managed_sdk", ["counters"] = CounterJson(counters),
                    ["phase"] = PhaseName(phase), ["phases"] = phases, ["phase_attribution"] = "attempt_completion",
                    ["omitted_records"] = omitted, ["records"] = records, ["pending_records"] = queue.Count,
                    ["detail_bytes"] = detailBytes, ["in_flight_uploads"] = inFlight,
                    ["event_count_contract"] = "sdk_batch_attempt_v1",
                    ["incomplete"] = incomplete || (state != "active" && inFlight != 0),
                    ["io_failures"] = ioFailures, ["last_error"] = lastError,
                    ["http_scope"] = "application_body_stream; excludes_headers_tls_tcp; not_server_receipt",
                    ["transport_scope"] = "sdk_invocation_including_repeated_request_serialization; final_response_only",
                    ["byte_source"] = "application_stream", ["rate_unit"] = "B/s",
                    ["peak_bytes_per_second"] = null, ["peak_availability"] = "no_timestamped_transfer_deltas",
                    ["process_network_bytes"] = null, ["process_network_availability"] = "not_collected"
                };
            }
        }
        private static JsonObject CounterJson(Dictionary<string, double>? values)
        {
            var result = new JsonObject();
            if (values is not null) foreach (var pair in values) result[pair.Key] = pair.Value;
            return result;
        }
        private void WriteLoop()
        {
            var checkpoint = Stopwatch.GetTimestamp();
            while (!queue.IsCompleted)
            {
                if (queue.TryTake(out var row, 100)) WriteRecord(row);
                if (Milliseconds(Stopwatch.GetTimestamp() - checkpoint) >= 1000)
                {
                    Checkpoint(); checkpoint = Stopwatch.GetTimestamp();
                }
            }
            Checkpoint();
        }
        private void WriteRecord(JsonObject row)
        {
            try
            {
                var bytes = Encoding.UTF8.GetBytes(row.ToJsonString() + "\n");
                lock (sync)
                {
                    if (detailWriterFailed || bytes.Length > options.SessionBytes - CheckpointReserve - detailBytes)
                    { omitted++; incomplete = true; return; }
                    // Reserve attempted bytes too: a failed partial write must not let the session exceed its limit.
                    detailBytes += bytes.Length;
                }
                var path = Path.Combine(DirectoryPath, "events.jsonl");
                RejectLinks(path);
                using (var file = new FileStream(path, FileMode.Append, FileAccess.Write, FileShare.Read)) file.Write(bytes);
                lock (sync) records++;
            }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or JsonException)
            { lock (sync) { detailWriterFailed = true; omitted++; ioFailures++; incomplete = true; lastError = "detail_write_failed"; } }
        }
        private void Checkpoint()
        {
            try { WriteSummary(DirectoryPath, Snapshot()); }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or JsonException)
            { lock (sync) { ioFailures++; incomplete = true; lastError = "summary_write_failed"; } }
        }
        private static double Milliseconds(long ticks) => ticks * (1000.0 / Stopwatch.Frequency);
        private static string PhaseName(DiagnosticsPhase value) => value.ToString().ToLowerInvariant();
        private sealed class Attempt : ISdkTrafficAttemptObserver
        {
            private readonly Session owner;
            private int completed;
            internal string Id { get; } = Guid.NewGuid().ToString("N");
            internal string Channel { get; }
            internal DiagnosticsPhase Phase { get; }
            internal Attempt(Session owner, string channel, DiagnosticsPhase phase) { this.owner = owner; Channel = channel; Phase = phase; }
            public void Complete(SdkTrafficAttemptResult result)
            {
                if (Interlocked.Exchange(ref completed, 1) == 0) owner.Complete(this, result);
            }
        }
    }
}
