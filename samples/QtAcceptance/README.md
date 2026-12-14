# Qt manual real-data acceptance

`guance_qt_acceptance` is an interactive Windows acceptance harness for the Qt adapter. It intentionally lives outside the production SDK targets. Environment variables are the primary configuration source; an ignored executable-local file can be used for non-secret DataKit settings during double-click testing.

The [Qt Session Replay control review archive](../../docs/qt-replay/README.md) contains the current visual comparison, dated reports, and captured evidence.

The executable supports both Native Handle ownership modes:

- `--mode standalone`: the Qt adapter creates, flushes, and destroys the Native Handle.
- `--mode mixed`: application C++ owns the Native Handle while Qt borrows it. The Overview tab includes a detach/direct-C++-Action/re-attach probe.

The application opens on **Control Catalog**. Choose **Qt Widgets** or **Qt Quick / QML**, then select a control in its category to operate the live example. **Back to Catalog** returns to the same category and scroll position. The catalog uses the same version-specific fixtures as the control regression suite. Composite controls such as table headers and tab buttons have individual entries. Optional graphics and print examples depend on the modules available in the Qt kit. Video playback is outside the current regression scope.

On the build machine, double-click `start-qt-acceptance.cmd` beside the executable to launch it with the corresponding Qt and SDK libraries. The catalog can be browsed without intake credentials. Configure the environment below for real-data acceptance.

### Local and remote photos

Open **Control Catalog → Qt Quick / QML → Images, Painting, and Shaders → Image-photos**, or **Qt Quick / QML → Open Qt Quick acceptance window**. The left `Image` reads the SpaceX Falcon 9 launch JPEG from `assets/rocket.jpg` beside the executable. The right `Image` fetches NASA’s Eileen Collins portrait over HTTPS. Both public-domain photographs come from [scikit-image’s sample data](https://scikit-image.org/docs/stable/api/skimage.data.html).

Wait for both labels to show **Ready**, then check that the same two photos appear on the correct sides in Session Replay. To test a different image host, set `GUANCE_QT_ACCEPTANCE_REMOTE_PHOTO_URL` to an HTTP(S) image URL before launching. With an unreachable URL, the right label should show **Failed** after the request fails and the local rocket should remain visible. Reopen the catalog entry to repeat the load.

For the Windows Qt 5.15.2 MSVC kit, place its matching OpenSSL 1.1 runtime DLLs beside the executable or on `PATH` so Qt Network can load the HTTPS photo.

The UI also contains independent tabs for Widgets, Qt Quick/QML, Qt Network, Qt WebEngine, and diagnostics. It starts a loopback HTTP server that:

- receives explicit and automatically discovered `QNetworkAccessManager` requests;
- displays only distributed-trace headers, never credentials or general request headers;
- serves the WebEngine Browser RUM, Log, and Replay page over `http://127.0.0.1`.

The WebEngine tab loads its test page on first selection and reuses it on
subsequent visits. A manual run that stays on other tabs produces no View for
`/web`. The automated web scenario selects the tab explicitly.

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

For a DataWay double-click launch, configure the acceptance build with
`-DQT_ACCEPTANCE_DATAWAY_CONFIG=<absolute-path-to-rum.local.json>`. The generated
`start-qt-acceptance.cmd` reads `datawayUrl`, `clientToken`, and `rumAppId` at
launch time and passes them to the application through its process environment.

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

### Real WebEngine DOM recording

The WebEngine adapter bridges an existing Browser RUM recorder; it does not inject
the recorder itself. Provide the official `@cloudcare/browser-rum` bundle before
running the WebEngine tab. This fixture was verified with version 3.3.6:

```powershell
npm install --prefix samples/QtAcceptance/web --no-save --package-lock=false @cloudcare/browser-rum@3.3.6
$env:GUANCE_QT_ACCEPTANCE_BROWSER_RUM_SCRIPT = (Resolve-Path 'samples/QtAcceptance/web/node_modules/@cloudcare/browser-rum/bundle/dataflux-rum.js').Path
$env:GUANCE_QT_ACCEPTANCE_WEB_PROBE = '1'
$env:GUANCE_QT_ACCEPTANCE_EXIT_AFTER_MS = '30000'
```

Alternatively, copy `dataflux-rum.js` beside the executable. The loopback server
serves that one configured file; the page uses the native bridge for telemetry
and needs no Browser-side token. A missing bundle is reported as unavailable,
rather than sending a synthetic empty DOM snapshot.

The scenario records real DOM insertion/removal, text/style changes, element
scrolling and an input update. Browser RUM privacy is set to `allow`. Verify
the initial and edited WebEngine input values in the decoded HTTP capture with:

```powershell
node src/Guance.Windows.Qt/tests/check_web_replay_capture.mjs <decoded-capture.json> --allow-input
```

This also checks the shared Native Session, Browser View and WebView slot IDs.
Append `--mouse` only after clicking **Browser click Action** with a real mouse;
the automated scenario's JavaScript `.click()` does not satisfy that check.
The checker requires matching down/up/click records in timestamp order, checks
the position against the Web viewport, and rejects duplicate DOM/input records
within a replay segment.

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
metadata, rejects both the masked input value and the hidden child marker, and optionally runs the
webclient's text-style renderer against every captured text node.
`--single-window` also rejects Widgets and QML full snapshots overwriting the
same View. Snapshots follow the window associated with the automatic View;
activate the intended window before requesting its snapshot.
Add `--mouse` for a complete real-click capture. It requires mouse down/up pairs,
positive initial native snapshot dimensions and an active native View Focus
interval at each pointer event, so an overlapping Browser View cannot silently
replace the native click target during playback selection. It checks positions
against the replay viewport and optionally calls the frontend's pointer converter.
Older captures that start with an empty Desktop snapshot or omit View intervals
fail these checks. An autorun that invokes button handlers without real mouse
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

### Process DPI simulation

Set `QT_SCALE_FACTOR` only in the acceptance process environment to exercise
factors `1`, `1.25`, `1.5`, and `2`. The effective DPR multiplies the native
display DPR, so compare with a factor-1 baseline. `FINAL_DIAGNOSTICS` records
the requested factor, actual Widgets/QML DPR, screen geometry, and settled
visual checkpoints. Web probes also record the Browser DPR, viewport, and
button bounds without reading the private input value.

With decoded captures and the corresponding diagnostics saved as JSON, use:

```powershell
node src/Guance.Windows.Qt/tests/check_replay_capture.mjs <capture.json> <webclient-root> --visual --single-window --metrics <run.metrics.json> --baseline-metrics <factor-1.metrics.json>
```

This compares each requested resize with the actual window size and a nearby
replay Meta/snapshot. At high factors, Qt or the window manager can constrain
QML windows to the available screen size. The actual size must still match
replay; the requested size alone is not evidence of the displayed geometry.
Process scaling does not by itself create a second screen or verify a Windows
cross-monitor DPI transition.

For a WebEngine capture, append `--metrics <run.metrics.json>` to
`check_web_replay_capture.mjs`. It compares Browser and Qt effective DPR,
the recorder's visual viewport, and the native WebView region. With `--mouse`,
it additionally requires down/up/click to stay inside the measured DOM button.
Matching events must target the same node in timestamp order, with at most one
CSS pixel of rounding drift per axis between press and release/click.
Browser metrics are sampled after the selected tab finishes layout;
the VisualViewport API retains fractional dimensions at non-integer factors.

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

### Continuous long-page scroll

Set `GUANCE_QT_ACCEPTANCE_SCROLL_PROBE=1` to add the **Continuous scroll**
Widgets tab, a QML Flickable page, and a long WebEngine document. Each has
40 alternating rows and content exceeding three viewports. The opt-in fixture
keeps the default click/DPI scenarios unchanged.

Use the real wheel and scrollbar, then click **Smooth scroll down**, pause at
the endpoint, and click **Smooth scroll up**. All three animate for 1.5 seconds;
WebEngine uses `requestAnimationFrame` so the motion also runs when Chromium's
optional smooth-scroll animation is disabled. These controls produce
actual UI motion, not fabricated Replay records. Diagnostics store only synthetic
scroll position/timestamp and content/viewport dimensions.

Check actual decoded HTTP payloads against the corresponding diagnostics:

```powershell
node src/Guance.Windows.Qt/tests/check_replay_scroll_capture.mjs <capture.json> <run.metrics.json>
node src/Guance.Windows.Qt/tests/check_replay_scroll_capture.mjs --self-test
```

The checker requires continuous motion in both directions, at least three replay
positions per motion, no gap above 200 ms while the actual position moves by more
than the existing 3-pixel endpoint tolerance, and endpoint error at
most 3 logical pixels. Recorded positions must follow the measured trajectory
within 8 pixels or 3% of viewport height, whichever is greater, allowing at most
100 ms of timestamp sampling tolerance. Raw same-time path error is reported too.
The raw largest gap is also retained: a slow integer scrollbar may
hold one pixel for longer than 200 ms, which does not require duplicate records.
These are fixture
acceptance budgets, not a video frame-rate
guarantee. An input-only Action, HTTP success, a final correct offset, or a sequence
of two-second full snapshots is insufficient. The checker also requires a native
pre-scroll baseline and rejects ambiguous Views. It reports protocol results only.
Native positions are reconstructed from the full baseline and subsequent Mutation
adds/updates/removes; checking only full snapshots would miss captured motion.
At normal 1x playback, additionally verify intermediate rows, direction, pauses,
clipping, privacy and lack of page-sized jumps. Record the online visual result
separately; a protocol pass alone must not be called final acceptance.

Widgets/QML also expose **Pause scroll** and **Continue scroll**. Set
`GUANCE_QT_ACCEPTANCE_SCROLL_DURATION_MS` (300–30000, default 1500) to leave
time for real manual pause/resume actions. `GUANCE_QT_ACCEPTANCE_NATIVE_ONLY=1`
omits the WebEngine tab for native-only View selection checks; mixed Browser/View
ownership must still be tested separately. These flags do not change SDK output.

1. Start Standalone and confirm the Overview reports SDK active, owned Handle, and default empty WebEngine policy rejection `PASS`.
2. In Widgets, edit **Public input** and **Masked input** with distinct sample values. Note the child label inside **Hidden container**, then click the action controls, resize the main window, and request a Replay snapshot.
3. Open the top-level Qt Quick window and repeat the same checks on its three controls. Exercise the QML actions, resize, and request a snapshot.
4. In Network, run both requests. The loopback status log must show `traceparent` for `GuanceNetworkAccessManager`; the ordinary manager only needs a successful Resource.
5. Switch between Overview, Widgets, and Control Catalog before opening WebEngine. Check that no `/web` View has been recorded for this run. Open WebEngine, switch away, and return twice. Check that the first visit loaded `/web` and the subsequent visits reused its `view_id`. Confirm automatic attachment, exercise Browser Action/Log/Replay/Error, then explicitly pin the page. Disable automatic instrumentation and confirm the pinned page remains attached. Test explicit detach and denied-host rejection.
6. Flush and confirm diagnostics show RUM, Replay, and Log upload successes with no terminal failures.
7. Repeat in Mixed mode. Run the detach/direct-C++-Action/re-attach probe and confirm its Handle delta, attach, and automatic results are all `PASS`.
8. In the Guance workspace, filter by `acceptance_run_id`, service, and the recorded time window. In both Widgets and QML Replay, check that the public value and its edits are readable, the masked value and its edits appear as asterisks, and the hidden container appears as one placeholder with its child label omitted. Also verify Session/View correlation and visibility of the WebEngine sample input and the Widgets and QML sample images.
9. Enable the continuous long-page fixture above. Check real wheel/scrollbar input and smooth motion in both directions in Widgets, QML and WebEngine; compare captured positions and watch normal-speed online replay. Page-sized jumps, missing intermediate motion or content escaping its scroll viewport fail acceptance.

Local queueing or HTTP success without matching backend evidence is not a pass.
