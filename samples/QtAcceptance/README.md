# Qt manual real-data acceptance

`guance_qt_acceptance` is an interactive Windows acceptance harness for the Qt adapter. It intentionally lives outside the production SDK targets. Environment variables are the primary configuration source; an ignored executable-local file can be used for non-secret DataKit settings during double-click testing.

The executable supports both Native Handle ownership modes:

- `--mode standalone`: the Qt adapter creates, flushes, and destroys the Native Handle.
- `--mode mixed`: application C++ owns the Native Handle while Qt borrows it. The Overview tab includes a detach/direct-C++-Action/re-attach probe.

The UI contains independent tabs for Widgets, Qt Quick/QML, Qt Network, Qt WebEngine, and diagnostics. It also starts a loopback HTTP server that:

- receives explicit and automatically discovered `QNetworkAccessManager` requests;
- displays only distributed-trace headers, never credentials or general request headers;
- serves the WebEngine Browser RUM, Log, and Replay page over `http://127.0.0.1`.

## Required environment

Set a RUM Application ID and exactly one usable intake route:

```powershell
$env:GUANCE_RUM_APP_ID = '<rum-app-id>'

# DataKit mode
$env:GUANCE_RUM_DATAKIT_URL = '<datakit-url>'

# Or DataWay mode
$env:GUANCE_RUM_DATAWAY_URL = '<dataway-url>'
$env:GUANCE_RUM_CLIENT_TOKEN = '<client-token>'
```

For a double-click/manual launch, an untracked `qt-acceptance.local.json` beside the executable may provide only the non-secret DataKit settings:

```json
{
  "rumAppId": "<rum-app-id>",
  "datakitUrl": "http://127.0.0.1:9529"
}
```

Process environment variables take precedence. DataWay client tokens remain environment-only; never commit the local runtime file.

Use a unique, non-sensitive run identifier for backend filtering:

```powershell
$env:GUANCE_QT_ACCEPTANCE_RUN_ID = 'qt-accept-20260814-170000'
```

The application never displays the intake URLs or token. It uses only synthetic user IDs and Replay privacy markers.

Intake compression follows the SDK default. Turning it off is a diagnostic comparison only and must not be treated as a pass for a candidate whose default compressed uploads fail:

```powershell
$env:GUANCE_QT_ACCEPTANCE_COMPRESS_INTAKE = '0'
```

When desktop automation cannot inject input, the optional autorun executes the same explicit SDK, Network, QML, WebEngine, Replay, Log, and Flush probes while keeping the UI open for inspection. Combine it with debug output to capture the final diagnostics JSON:

```powershell
$env:GUANCE_QT_ACCEPTANCE_AUTORUN = '1'
$env:GUANCE_QT_ACCEPTANCE_DEBUG = '1'
```

For a bounded automated run, set `GUANCE_QT_ACCEPTANCE_EXIT_AFTER_MS=20000`.
The harness closes its independent Qt Quick window with the main window so the
application event loop can finish normally. Debug output includes status probes,
`FINAL_DIAGNOSTICS`, and shutdown checkpoints. The WebEngine autorun selects its
tab and waits (up to 10 seconds) for the page and bridge before invoking probes.
An external runner should still enforce a timeout and record abnormal exits.

## Candidate build verification

Historical verification before the split-package merge, from clean build directories without diagnostic C++ flags:

- Qt 6.8.3 with MSVC v143: default build passed and CTest passed 20/20.
- Qt 5.15.2 with MSVC v142: default build passed and CTest passed 20/20.

These counts are historical, not a claim that a later candidate passed the current matrix.
For captured replay protocol checks, use a Node version supporting `stripTypeScriptTypes`:

```powershell
node src/Guance.Windows.Qt/tests/check_replay_capture.mjs <decoded-capture.json> [webclient-root] --single-window
```

The checker consumes decoded actual HTTP captures, checks text styles and viewport
metadata, rejects the synthetic private input marker, and optionally runs the
webclient's text-style renderer against every captured text node.
`--single-window` also rejects Widgets and QML full snapshots overwriting the
same View. Snapshots follow the window associated with the automatic View;
activate the intended window before requesting its snapshot.
Add `--mouse` for a complete real-click capture. It requires mouse down/up pairs,
checks positions against the replay viewport, and optionally calls the frontend's
pointer converter. An autorun that invokes button handlers without real mouse
input does not satisfy this check.

For the visual fixture, set `GUANCE_QT_ACCEPTANCE_VISUAL_PROBE=1` before launch.
It runs without mouse input: moves/resizes Widgets from 1120x820 to 960x700,
opens QML at 620x520, resizes it to 760x600, and switches back to Widgets.
The fixture uses a Widgets palette of `#123456`, the QML background `#f5f7fb`,
and a 1.25x scaled QML rectangle/text pair with half-transparent colors.
Add `--visual --single-window` to the capture checker to verify CSS color order,
transparent text backgrounds, scaled geometry/font size, matching window/Meta
dimensions, and that repeated native window registration does not overwrite Qt
wireframes with Window placeholders. This fixture is independent of `--mouse`;
use real clicks separately when checking pointer alignment.

`qt_modules_smoke` loads the documented QML Replay enum syntax, so both Qt versions protect `Replay.MaskAllInputs`, `Replay.HideTouches`, and `Replay.AllowImages` against registration regressions.

## Qt 6 build

Build and install the SDK first:

```powershell
$cmake = 'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$qtKit = 'D:\Dev\Qt\6.8.3\msvc2022_64'
$sdkBuild = '.build\qt6-acceptance'
$sdkInstall = '.build\qt6-acceptance-install'

& $cmake -S src/Guance.Windows.Native -B $sdkBuild -A x64 `
  -DBUILD_TESTING=ON `
  -DGUANCE_WINDOWS_NATIVE_BUILD_QT_ADAPTER=ON `
  -DGUANCE_WINDOWS_NATIVE_BUILD_QT_WEBENGINE=ON `
  -DGUANCE_WINDOWS_NATIVE_BUILD_REPLAY=ON `
  "-DCMAKE_PREFIX_PATH=$qtKit"
& $cmake --build $sdkBuild --config Release --parallel 2
& $cmake --install $sdkBuild --config Release --prefix $sdkInstall

$appBuild = '.build\qt6-manual-acceptance'
& $cmake -S samples/QtAcceptance -B $appBuild -A x64 `
  "-DCMAKE_PREFIX_PATH=$sdkInstall;$qtKit"
& $cmake --build $appBuild --config Release --parallel 2
```

Run with a process-local PATH:

```powershell
$env:PATH = "$qtKit\bin;$sdkInstall\bin;$env:PATH"
& "$appBuild\Release\guance_qt_acceptance.exe" --mode standalone
& "$appBuild\Release\guance_qt_acceptance.exe" --mode mixed
```

## Qt 5 build

Use separate build/install directories and the VS 2022 v142 toolset:

```powershell
$qtKit = 'D:\Dev\Qt\5.15.2\msvc2019_64'
$sdkBuild = '.build\qt5-acceptance'
$sdkInstall = '.build\qt5-acceptance-install'

& $cmake -S src/Guance.Windows.Native -B $sdkBuild -A x64 -T v142 `
  -DBUILD_TESTING=ON `
  -DGUANCE_WINDOWS_NATIVE_BUILD_QT_ADAPTER=ON `
  -DGUANCE_WINDOWS_NATIVE_BUILD_QT_WEBENGINE=ON `
  -DGUANCE_WINDOWS_NATIVE_BUILD_REPLAY=ON `
  "-DCMAKE_PREFIX_PATH=$qtKit"
& $cmake --build $sdkBuild --config Release --parallel 2
& $cmake --install $sdkBuild --config Release --prefix $sdkInstall

$appBuild = '.build\qt5-manual-acceptance'
& $cmake -S samples/QtAcceptance -B $appBuild -A x64 -T v142 `
  "-DCMAKE_PREFIX_PATH=$sdkInstall;$qtKit"
& $cmake --build $appBuild --config Release --parallel 2
```

## Manual evidence checklist

1. Start Standalone and confirm the Overview reports SDK active, owned Handle, and default empty WebEngine policy rejection `PASS`.
2. In Widgets, edit the synthetic marker, click all controls, resize the main window, and request a Replay snapshot.
3. Open the top-level Qt Quick window, exercise every QML control, edit the synthetic marker, resize, and request a snapshot.
4. In Network, run both requests. The loopback status log must show `traceparent` for `GuanceNetworkAccessManager`; the ordinary manager only needs a successful Resource.
5. In WebEngine, confirm automatic attachment, exercise Browser Action/Log/Replay/Error, then explicitly pin the page. Disable automatic instrumentation and confirm the pinned page remains attached. Test explicit detach and denied-host rejection.
6. Flush and confirm diagnostics show RUM, Replay, and Log upload successes with no terminal failures.
7. Repeat in Mixed mode. Run the detach/direct-C++-Action/re-attach probe and confirm its Handle delta, attach, and automatic results are all `PASS`.
8. In the Guance workspace, filter by `acceptance_run_id`, service, and the recorded time window. Verify Session/View correlation and confirm the synthetic Widgets, QML, and WebEngine privacy markers are absent from Replay.

Local queueing or HTTP success without matching backend evidence is not a pass.
