# Guance Windows Qt adapter

The Qt adapter supports Qt 5.15 and Qt 6 on Windows with C++17. It is split into optional Core, Widgets, QML/Qt Quick, Network, and WebEngine capabilities while shipping one adapter runtime.

## Ownership modes

Standalone mode lets the adapter own the Native SDK Handle:

```cpp
guance::qt::Config config;
config.datakitUrl = "http://127.0.0.1:9529";
config.rumAppId = "my-rum-app";
config.sessionReplayEnabled = true;

QString error;
guance::qt::Sdk::instance().initialize(config, &error);
guance::qt::Sdk::instance().enableAutomaticInstrumentation({}, &error);
```

Mixed mode borrows a Handle created by application C++ code. Direct C++ and Qt events are both collected into the same Native Session. The adapter never destroys a borrowed Handle:

```cpp
guance_sdk_handle handle = guance_sdk_init_v2(&nativeConfig);
guance::qt::Sdk::instance().attach(handle);
guance::qt::Sdk::instance().enableAutomaticInstrumentation();

// Before the application-owned Handle is destroyed:
guance::qt::Sdk::instance().detach();
guance_sdk_shutdown(handle);
```

The adapter is process-wide. Repeating `initialize`, or attaching the same Handle, is idempotent. Attaching a different Handle while one is active fails. `aboutToQuit` flushes both modes, shuts down an owned Handle, and only detaches a borrowed Handle.

Qt sampling rates are percentages from 0 to 100. For example, `config.sessionReplaySamplingRate = 10.0f` samples 10% of normal sessions for Replay. `sessionSamplingRate`, `sessionOnErrorSamplingRate`, `sessionReplayOnErrorSamplingRate`, and the Trace and Log `samplingRate` options use the same units.

## CMake and vcpkg

The vcpkg features are:

- `qt-core`: lifecycle plus the Qt-style manual API.
- `qt-widgets`: automatic Widgets Views, Actions, and Replay.
- `qt-qml`: Qt Quick instrumentation and `Guance.Windows 1.0` QML types.
- `qt-network`: Resource tracking for existing managers and full pre-send tracing through `GuanceNetworkAccessManager`.
- `qt-webengine`: trusted-origin Browser RUM and Session Replay bridging.
- `qt-adapter`: Core, Widgets, QML, and Network; WebEngine remains opt-in.

Link the narrowest exported targets required by the application:

```cmake
find_package(GuanceWindowsNative CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE
    Guance::WindowsQtWidgets
    Guance::WindowsQtQml
    Guance::WindowsQtNetwork)
```

Manual source builds use the corresponding `GUANCE_WINDOWS_NATIVE_BUILD_QT_*` CMake options. The aggregate `GUANCE_WINDOWS_NATIVE_BUILD_QT_ADAPTER` option excludes WebEngine.

Qt features do not install Session Replay by default. Select `guance-windows-native[qt-adapter,replay]` for Widgets/QML Replay, adding `qt-webengine` when needed. Source builds additionally set `GUANCE_WINDOWS_NATIVE_BUILD_REPLAY=ON`. Deploy the matching `guance_windows_replay.dll` beside `guance_windows_native.dll` and enable Replay in the SDK configuration. Without the optional component, RUM, Log, Trace, and Qt instrumentation remain available; Replay records are rejected safely. `Sdk::diagnostics()["sessionReplayAvailable"]` reports component availability.

The source adapter supports MSVC 2019/2022 builds for x64, x86, and ARM64 with either shared or static Qt/native libraries. The first full Qt runtime/CI lane and the current vcpkg port are dynamic x64. UWP, MinGW, Qt 4, and non-Windows targets are not supported.

## Qt Quick and QML

Call `guance::qt::registerQmlTypes()` before loading QML, or enable automatic QML instrumentation. The module exposes a `GuanceRum` singleton and control-level Replay privacy:

```qml
import Guance.Windows 1.0

TextField {
    Replay.textPrivacy: Replay.MaskAllInputs
    onAccepted: GuanceRum.startView("search-results")
}
```

Top-level Qt Quick windows are discovered automatically. Business routes remain explicit through `GuanceRum.startView` or `Sdk::startView`; by default both explicit and automatic View calls follow the Native Core View lifecycle. For a business page that spans floating panels and dialogs, set `AutomaticInstrumentationOptions::enableAutomaticViews` to `false` and manage the page with `startView` and `stopView`. Window changes then preserve the page and its Action and Log associations while Replay follows the foreground window.

## Network instrumentation

`GuanceNetworkAccessManager` starts a Resource before dispatch and injects Trace headers only when they are absent. Attaching or automatically discovering an existing application-thread `QNetworkAccessManager` is best effort: Resources can be observed after dispatch, but request headers cannot reliably be changed at that point. Managers owned by a worker thread should use a `GuanceNetworkAccessManager` created in that thread instead of cross-thread event filtering.

## WebEngine security

WebEngine is disabled by the aggregate feature and must be selected explicitly. Configure trusted top-level hosts before automatic or explicit attachment:

```cpp
guance::qt::WebEngineOptions web;
web.allowedHosts = QStringList{"app.example.com", "*.trusted.example"};
web.deniedHosts = QStringList{"private.trusted.example"}; // deny always wins
web.shouldAttach = [](const QUrl& url) { return url.scheme() == "https"; };
guance::qt::WebEngineInstrumentation::configure(web);
```

An empty host list with no callback denies attachment. When both are present, the host allow-list and callback must pass; deny rules always win. Explicit and automatic paths enforce the same policy. The bridge uses a random per-page token, a versioned envelope, same-origin/top-frame checks, message size and rate limits, and one-way reporting. A page without a Channel gets an adapter-owned `QWebChannel`; an existing business Channel is reused for random object registration. In both cases its JavaScript transport handler is left untouched, and the adapter drains a bounded one-way page queue instead of creating a competing Channel client.

`WebEngineInstrumentation::attach(page)` pins an explicit integration. Disabling automatic instrumentation removes automatically discovered pages but leaves pinned pages active until `detach(page)` is called.

To collect Web RUM, load and initialize the official Browser RUM SDK in the
trusted page. It collects Web views, actions, resources, and errors. The Qt
adapter forwards those events to the Windows SDK. For DOM replay, also start
the Browser SDK's Session Replay recorder. With Widgets replay enabled, the containing `QWebEngineView`
is represented as a WebView region with a stable slot ID; Browser replay records
carry that same ID so the player embeds DOM inside the native window. Chromium
internal widgets are excluded from that region. See
`samples/QtAcceptance/README.md` for a real DOM recording fixture.

## Session Replay and privacy

Widgets and Qt Quick use control-level mappers. Defaults mask all text and images while retaining touch locations. Per-object overrides inherit down the QObject tree; text, touch, and hidden-window policies are also synchronized to Native Replay for Qt windows collected by both paths. Captures default to 2,000 nodes, depth 64, 256 text characters, 512 attribute characters, a 10-second periodic reconciliation interval, 512 KiB per allowed image, and 1,024 pixels per image dimension.

Visible Widgets changes and Qt Quick frames are reconciled at most once per 100 ms. The first scene in each View is a full snapshot; actual geometry, content and clipping changes use Mutation records with stable object IDs. Unchanged scenes produce no records. Viewport changes and painting-order changes establish a new full baseline. Scroll clipping is carried on each wireframe, including intersections of clipping ancestors. Serialization uses one worker with one replaceable pending scene; independent dependent deltas are never coalesced by the transport. Resize and input interaction records retain their existing coalescing keys.

An embedded custom QWidget that paints a chart or report in `paintEvent()` can contribute its visible pixels as a PNG. This fallback runs on otherwise unmapped drawing surfaces without a layout when both text and image privacy permit raster capture. Qt renders the widget's own clipped surface. Child controls retain their individual privacy settings. Images follow the configured dimension and byte limits, and ordinary uniform backgrounds keep their shape representation.

Tab labels and editor viewports are mapped explicitly. QML backgrounds follow negative-z painting order, and composite control text is emitted once from its painted leaf. Windows native QML theme items use palette-based shapes and borders; this is a semantic wireframe representation, not a pixel-exact reproduction of the operating-system theme or arbitrary custom painting.

Qt Replay, WebEngine bridging, and their wire formats are experimental in this first release. The common Qt API and ownership contract are stable.
