# Guance.Windows.SessionReplay

Install this package at the exact same version as `Guance.Windows`. Starting
with `0.1.0-alpha.9`, applications using Replay must add this package when
upgrading. Ordinary RUM, Log, and Trace only require the core package.

```powershell
dotnet add package Guance.Windows.SessionReplay --version <core-version>
```

Existing configuration, recording, and privacy calls stay in the core API:

```csharp
using Guance.Windows;

var client = GuanceSdk.Init(new GuanceConfig
{
    RumAppId = "your-rum-app-id",
    DatakitUrl = "http://127.0.0.1:9529",
    SessionReplay = new RumSessionReplayConfig
    {
        Enabled = true,
        SamplingRate = 100f
    }
});
GuanceSdk.EnableAutomaticInstrumentation();
if (client.IsSessionReplayAvailable)
    GuanceSdk.StartSessionReplayRecording();
```

Installation does not enable recording by itself. Replay remains experimental
and follows the core SDK's session sampling and privacy configuration. Stop
recording with `GuanceSdk.StopSessionReplayRecording()` and await
`GuanceSdk.ShutdownAsync()` when the application exits.

If Replay is enabled but the component is missing, incompatible, or cannot be
loaded, the core emits a `session_replay_component` diagnostic and continues
other telemetry. This managed package does not ship the Native Replay DLL;
C/C++ and Electron hosts obtain that DLL through their own optional runtime.
