# Electron Sample

Electron native-bridge RUM, Log, Trace, and experimental Session Replay sample.

The adapter separates initialization ownership from page collection policy:
`initializeElectronMonitoring()` lets Electron Main create and own the Native
Host for a full Electron application, while `connectElectronMonitoring()`
connects selected Electron pages to an SDK instance already initialized and
owned by a C++ application through a named-pipe Adapter. Both modes use the
same `defaultPage` plus `pages` overrides, preload arguments, and trusted
`webContents` registry.

Configuration, collector-only Browser initialization, native ownership boundaries, Replay opt-in, run instructions, and verification are documented in the [official Electron integration guide](https://docs.guance.com/real-user-monitoring/windows/advanced-electron/).

Compatibility scope: this directory preserves the Electron `22.3.27` Windows x64 baseline targeting Windows 7 SP1 through Windows 11 after migration to `@cloudcare/electron-native-adapter`. The npm Full Mode and vcpkg Mixed Mode fixtures retain Electron `43.4.0` for modern Windows coverage and can also run against the Electron 22 runtime. The renderer remains compiled for Chromium 108. Node.js `>=22.12` is required for development tools, not on the machine running the packaged application. The managed `Guance.Windows` SDK remains a Windows 10+ target.

This is a legacy compatibility and acceptance sample, not a production application or part of the NuGet package. Electron 22 is end-of-life and receives no upstream security updates. See the [Electron Windows 7/8/8.1 support notice](https://www.electronjs.org/blog/electron-22-0). Runtime checks on a modern Windows machine do not replace acceptance tests on Windows 7 SP1, 8, and 8.1.

The main process also translates each window's `unresponsive`/`responsive` and
`render-process-gone` signals into a strict, allow-listed native bridge command.
Renderer hangs are reported only after recovery, with one measured duration per
incident. Browser RUM continues to own renderer JavaScript long tasks. This
adapter observes renderer/window process events; it does not claim to recover a
crash of the Electron main process itself.

Full Mode development and `package:win` consume one npm tarball containing the
JS adapter and Windows runtime. Stage it with
`../../build/install-electron-npm-tarballs.ps1 -MainTarball <adapter.tgz>` before installing dependencies. No native build
is needed for Full Mode. The packaging helper places the runtime outside ASAR
under `resources/native`; startup resolves it automatically. Set
`GUANCE_ELECTRON_NATIVE_DIRECTORY` only for an explicit local native build override.
The target machine needs the Microsoft Visual C++ v14 x64 Redistributable and UCRT.

Quick start after staging the tarball:

```powershell
npm install
npm run dev
```

To run the documented C++-owned mode, build the Native targets and start the
C++ host in a separate terminal. The host calls `guance_sdk_init()` before it
opens the named pipe and keeps ownership of that SDK Handle:

```powershell
npm run native:build
$env:GUANCE_RUM_NATIVE_DATAKIT_URL = "http://127.0.0.1:9529"
$env:GUANCE_RUM_NATIVE_APP_ID = "<rum-application-id>"
$env:GUANCE_RUM_NATIVE_SERVICE = "native-desktop-client"
$env:GUANCE_RUM_NATIVE_ENV = "prod"
$env:GUANCE_RUM_NATIVE_VERSION = "1.0.0"
$env:GUANCE_RUM_NATIVE_CACHE_PATH = "$env:LOCALAPPDATA\Guance\native-owned-cache"
$env:GUANCE_RUM_NATIVE_SESSION_SAMPLING_RATE = "100"
$env:GUANCE_RUM_NATIVE_LOG_ENABLED = "1"
$env:GUANCE_RUM_NATIVE_TRACE_ENABLED = "1"
$env:GUANCE_RUM_NATIVE_TRACE_SAMPLING_RATE = "100"
$env:GUANCE_RUM_NATIVE_TRACE_TYPE = "w3c_traceparent"
$env:GUANCE_RUM_NATIVE_OWNED_EXIT_ON_DISCONNECT = "1"
& "..\..\src\Guance.Windows.Native\bin\win-x64\guance_windows_electron_native_owned_host.exe"
```

Then connect Electron from a second terminal:

```powershell
npm run start:native-owned
```

The capabilities handshake contains only RUM, Log, Replay, Trace, privacy, and
debug switches. It does not expose the intake URL, Client Token, application ID,
cache path, or upload settings to Electron. Closing Electron disconnects the
pipe; `connectElectronMonitoring()` does not shut down the C++ SDK Handle. The
sample-only `GUANCE_RUM_NATIVE_OWNED_EXIT_ON_DISCONNECT=1` setting lets the C++
host decide to shut itself down after the client disconnects.

The Electron and managed samples share `../rum.local.json`. Copy `../rum.local.json.example`, then edit the ignored local file. This flat file is a Sample-only compatibility input; Electron normalizes it in the main process to common `transport`/`application`/`runtime` settings plus parallel `rum`, `log`, and `trace` capability objects. Environment variables override matching JSON values. Do not ship a token-bearing local file or expose it to renderer assets in production.

Keep environment-specific endpoints outside the repository. Use `GUANCE_RUM_DATAKIT_URL` for the intake endpoint and `GUANCE_RUM_WEBVIEW_URL` or `GUANCE_RUM_ELECTRON_REMOTE_URL` for the remote renderer URL. RUM is controlled independently by `GUANCE_RUM_ENABLED` and `GUANCE_RUM_SESSION_SAMPLING_RATE`; Browser Log by `GUANCE_LOG_ENABLED` and `GUANCE_LOG_SAMPLING_RATE`; Browser Trace header injection by `GUANCE_TRACE_ENABLED`, `GUANCE_TRACE_SAMPLING_RATE`, `GUANCE_TRACE_TYPE`, and the comma-separated `GUANCE_TRACE_ALLOWED_URLS` allow-list. Sampling values are percentages from 0 through 100 and may contain decimals. The former `*SAMPLE_RATE` variables and `GUANCE_RUM_ALLOWED_TRACING_URLS` remain compatible for the first migration phase. See the [official Electron integration guide](https://docs.guance.com/real-user-monitoring/windows/advanced-electron/) for the normalized production shape.

Disk and network budgets are also configurable in `rum.local.json`: `maxCacheBytes`, `maxCacheFiles`, `maxCacheAgeSeconds`, `maxBatchItems`, `maxBatchBytes`, `maxUploadBytesPerSecond`, `uploadBurstBytes`, `maxUploadRequestsPerSecond`, and `maxUploadBatchesPerCycle`. Matching `GUANCE_RUM_*` environment variables override the file values.

Session Replay is experimental and disabled by default. Set `GUANCE_RUM_SESSION_REPLAY_ENABLED=true` (or `sessionReplayEnabled: true` in `rum.local.json`) to enable and verify it; the renderer sends rrweb records through the native bridge and does not upload Replay directly.

Build and verify the standalone Windows x64 desktop application:

```powershell
npm run acceptance:win
```

Then run:

`release/GuanceWindowsElectronSample-win32-x64/GuanceWindowsElectronSample.exe`

The output is an unsigned, unpacked local acceptance application. Keep the adjacent DLLs and `resources` directory with the executable.
