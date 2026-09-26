# Guance.Windows.Diagnostics

Optional local diagnostics for the Guance Windows SDK. Install the same version
as `Guance.Windows`; the package enforces this dependency. Collection is off by
default and begins only after `Start()`.

```csharp
using Guance.Windows.Diagnostics;

// Use a private directory dedicated to this process role.
using var diagnostics = new WindowsDiagnostics(diagnosticsDirectory);
var sessionId = diagnostics.Start();
// Run the application and its SDK uploads as usual.
diagnostics.Stop();
diagnostics.ExportSession(sessionId, newExportDirectory);
```

RUM, Log, and Session Replay upload attempts include application-stream body
byte counts, HTTP status, duration, transport errors, and retry information.
Unavailable values are distinct from zero. These are not packet-level or
bandwidth measurements. Diagnostics exclude event payloads and credentials,
and the collector never uploads its records.

Session storage defaults to 20 MiB, directory storage to 100 MiB, and retention
to seven days. Stopping collection does not flush, cancel, or stop SDK uploads.
