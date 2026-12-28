# Guance.Windows.Native Changelog

All notable changes to `Guance.Windows.Native`, distributed through the
`guance-windows-native` vcpkg port, are recorded here.

## [0.1.0-alpha.13]

### Fixed

- Overlapping requests now keep distinct, stable Resource IDs in the Native C API, including when a request finishes on a different thread.
- The disk cache retries batches after transient write, flush or rename failures and recovers complete records from partially written batches.
- Qt Widgets Replay improves table and calendar selection colors, header text and sort indicators. It also captures more custom cell content, including rich text, checkboxes and buttons.
- Qt Widgets and Qt Quick Replay now encode PNGs off the GUI thread. If capture exceeds its time budget, the SDK discards the incomplete snapshot, keeps the previous scene and schedules one retry. This prevents a partial update from removing controls that are still visible.
- Qt Network now completes Resource tracking for replies that finished before instrumentation attached. Qt Network and WebEngine also clean up subscriptions when managers or pages are detached or replaced.
- Replay removes stale window registrations and privacy overrides for destroyed windows and Qt objects.

### Changed

- Each Native SDK instance tracks up to 4,096 active Resources across manual and automatic collection. Starting another Resource at capacity evicts the oldest active one. A later stop for an evicted Resource produces no event.
- The in-memory Replay buffer for sessions sampled on error retains up to 60 seconds, 128 segments or 8 MiB, whichever limit is reached first. Older segments are discarded first.

### Integration notes

- The IDs returned by `guance_rum_start_resource` and `guance_rum_start_auto_resource` are SDK-owned. Copy the ID immediately if a request may outlive eviction. The borrowed pointer expires when the Resource stops, is evicted or the SDK shuts down.

### Known limitations

- Qt Replay remains experimental. A cold start can exceed the capture budget before a complete scene is available. A table sort indicator can appear vertically offset.

## [0.1.0-alpha.12]

### Added

- Qt 5.15 and Qt 6 applications can initialize the SDK from Qt or attach to an application-owned Native handle to share its RUM session. Widgets and Qt Quick can automatically track window Views, Actions and long tasks. Qt Network adds HTTP Resource and Trace instrumentation.
- Experimental Session Replay for Widgets and Qt Quick supports per-control privacy settings. Trusted Qt WebEngine pages can forward Browser RUM, Logs and DOM replay from the Browser SDK to the host. Framework integrations can submit snapshots to the same Native session through the versioned Replay C ABI.
- Native RUM events report the names of custom context attributes in `custom_keys`. For embedded WebView RUM, the SDK combines names from the page and the host and excludes reserved protocol keys.

### Integration notes

- For a dynamic `x64-windows` vcpkg build, select `guance-windows-native[qt-widgets]` for Widgets or `[qt-adapter]` for Core, Widgets, QML and Network. Select `qt-webengine` separately for embedded pages. To record Replay, add the `replay` feature and enable recording in the SDK.
- Applications that manage business pages with `startView` and `stopView` can set `AutomaticInstrumentationOptions::enableAutomaticViews` to `false` so floating panels and dialogs retain their page, Action and Log associations. Automatic window Views remain enabled by default.
- Qt sampling rates use percentages from `0` through `100`. For example, setting `Config::sessionReplaySamplingRate` to `10.0f` selects 10% of ordinary sessions for Replay when recording is enabled.

### Known limitations

- In experimental Qt Widgets Replay, selection colors can differ in tables and calendars. Sort indicators and content drawn by custom item delegates, including rich text and cell buttons, may be missing.

## [0.1.0-alpha.11]

### Added

- Electron host telemetry now reports the installed npm adapter version as `electron` in the `sdk_pkg_info` JSON tag. Browser RUM and Logs also include the Browser SDK version as `web` when available, in both Full and Mixed Mode. The Windows host `sdk_name` and `sdk_version` remain unchanged.

### Fixed

- Fixed a regression introduced in `0.1.0-alpha.10` that rejected Browser Session Replay full snapshots and incremental records forwarded by the Electron Bridge, preventing Replay segments from being uploaded. The legacy `session_id` argument remains optional and ignored; Native Core retains ownership of the Session identity.

### Upgrade notes

- Electron Full Mode applications using Replay must upgrade the base Windows Native runtime and optional Replay supplement together to the same version and architecture. Mixed Mode applications must upgrade the host's `guance-windows-native[replay]` dependency. The Replay fix does not require changes to the npm adapter JavaScript or managed NuGet Replay implementation.
- Reporting the `electron` package version requires `@cloudcare/electron-native-adapter` version `0.1.0-alpha.6` or later.

## [0.1.0-alpha.10]

### Added

- Optional same-version `guance_windows_replay.dll`, selected through the vcpkg `replay` feature. The core loads it from its own directory only when Replay is enabled and validates its module ABI and SDK version.
- `guance_rum_is_session_replay_available()` to inspect optional component availability without changing existing configuration structures or Replay control APIs.
- Separate Windows x64, x86, and ARM64 Electron Replay supplement archives and checksums alongside the base runtime archives.

### Changed

- The default Native package no longer includes the Replay implementation. Existing Replay applications must select `replay` and deploy its DLL beside the core DLL.
- Missing, incompatible, or unloadable Replay components disable Replay with a diagnostic while RUM, Log, and Trace remain available. Electron Bridge capability negotiation now requires the actual Replay component.
- Electron Full Mode installs Replay explicitly at build time through adapter `--with-replay` or `--replay-archive`; Mixed Mode uses the host's vcpkg `replay` feature.

## [0.1.0-alpha.9]

### Added

- ABI-safe v2 SDK, Log, and Trace configuration structures and entry points with finite percentage sampling values from `0` through `100`. Existing structures and entry points retain their deprecated `0`-through-`1` fields and ABI.
- Automatic application version detection from executable version metadata when no version is configured.

### Changed

- Electron Native hosts accept the new `*SAMPLING_RATE` environment variables while preserving the former `*SAMPLE_RATE` variables for compatibility.

## [0.1.0-alpha.8]

### Added

- Android-compatible `sdk_data_id` values for Native RUM and Log records, including Electron bridge telemetry.
- Versioned Windows x64, x86, and arm64 Electron runtime archives and checksums published with vcpkg SDK releases for npm adapter distribution.

### Changed

- Native RUM and Log writes now enter a bounded in-memory queue and persist on a dedicated worker, reducing caller-side disk I/O and upload churn. Explicit flush and shutdown provide a persistence barrier.
- Persistent caches are now isolated by application, intake URL, and credential. Existing unscoped queues are retained without automatic migration or upload.
- The `electron-bridge` vcpkg feature is deprecated and retained for one transition cycle. New Full Mode applications use the npm adapter with its bundled Windows runtime; Mixed Mode continues to use the native SDK from vcpkg.

### Fixed

- Active Views now persist initial, periodic, and terminal updates while retaining their identity and sampling state.
- Native event context remains consistent during concurrent user and session identity updates.
- Telemetry containing line breaks no longer corrupts native batch boundaries.
- Cache leases now use recoverable instance ownership to prevent concurrent consumers from reclaiming live batches and to recover abandoned batches.

### Removed

- The duplicate `electron-adapter` vcpkg feature and bundled JavaScript files; Electron applications now install `@cloudcare/electron-native-adapter` with npm.

## [0.1.0-alpha.7]

### Fixed

- Native RUM and Log uploads now emit zlib-wrapped Deflate bodies compatible with `Content-Encoding: deflate` receivers.

## [0.1.0-alpha.6]

### Added

- Automatic Deflate compression for Native RUM and Log intake uploads, with a configurable partial-batch flush interval.
- Persistent anonymous user identifiers scoped by RUM application ID and shared across Native and Electron telemetry.
- Automatic application launch Actions for Native and Electron integrations.

### Fixed

- Session Replay no longer uploads segments without an associated View ID.

## [0.1.0-alpha.5]

### Added

- An opt-in `electron-adapter` vcpkg feature that installs the SDK-owned Electron Main Process and Preload entry points for Mixed Mode applications.
- An in-process Electron Bridge Server C API for forwarding Browser telemetry through an application-owned SDK handle.
- Browser Log and Browser Session Replay forwarding through the Electron adapter for both Full Mode and Mixed Mode.

### Changed

- The `electron-bridge` vcpkg feature now includes the Electron adapter alongside the Full Mode Bridge executable.
- Electron Session Replay now follows the authoritative Native Bridge enablement and privacy capabilities, and rejects Replay input when Native Replay is disabled.

## [0.1.0-alpha.4]

### Added

- An extended native Action API for actions that require explicit completion.
- `guance_sdk_get_version()` for reading the release version compiled into the native runtime.
- `guance_sdk_write_electron_bridge_line(...)` for routing validated Browser RUM, launch, error, log, and Replay bridge messages into an application-owned SDK handle.
- `guance_rum_add_launch_action_ext(...)` for associating a measured launch Action with an existing Browser View.

### Changed

- Action tracking now applies frequency protection, view-change completion, and a five-second maximum duration consistently with the managed SDK.
- Native crash and application-not-responding events now use the shared RUM error taxonomy and field layout.
- Native RUM, Log, and Session Replay payloads now report the compiled SDK release through `sdk_version`.
- Electron bridge ingestion now keeps Native Core authoritative for Session identity instead of accepting a Browser-provided Session override.
- Electron cold-launch Actions now associate with the first main Browser View when it becomes available, with a bounded fallback when no View arrives.

## [0.1.0-alpha.3]

### Added

- Native RUM and log data-modifier callbacks for changing existing tags and fields before caching.
- Optional HTTP request and response header collection with configurable sensitive-header redaction.
- An opt-in `electron-bridge` vcpkg feature that installs `guance_windows_electron_bridge.exe` and its native runtime dependency.

### Changed

- URL and HTTP-header privacy rules now run consistently after application data modifiers.
- Native Resource completion can attach request and response headers for SDK-side privacy filtering.

## [0.1.0-alpha.2]

### Added

- Native crash and UI hang monitoring with next-start recovery reporting.
- Automatic WinHTTP trace propagation and resource collection support.
- Native console integration sample and expanded public C/C++ SDK headers.

### Changed

- Hardened native package, CMake, release-tag, and vcpkg registry validation.
- Expanded Electron native bridge and experimental Session Replay diagnostics.

## [0.1.0-alpha.1]

### Added

- Initial experimental Windows x64 dynamic-library release.
- Stable C ABI entry points for RUM, distributed tracing, logging, native monitoring, and diagnostics.
- Installable `GuanceWindowsNative` CMake package with the `Guance::WindowsNative` target.
- Bounded file-backed queues without a default SQLite dependency.
- Opt-in experimental Session Replay, disabled by default at runtime.
