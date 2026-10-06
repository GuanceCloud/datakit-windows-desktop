# Guance.Windows Changelog

All notable changes to the managed `Guance.Windows` NuGet package are recorded here.

## [Unreleased]

## [0.1.0-alpha.9]

### Added

- Optional `Guance.Windows.SessionReplay` package with an exact-version dependency on the core SDK. Existing Replay configuration, recording, and privacy APIs remain in `Guance.Windows`.
- Optional `Guance.Windows.Diagnostics` package for local RUM, Log, and Session Replay upload diagnostics, with an exact-version dependency on the core SDK. Collection is disabled by default and starts only when explicitly requested.
- Diagnostic session start/stop, summaries, paged records, export, retention, bounded storage, and interrupted-session recovery. Diagnostics do not upload their own records or contain event payloads or credentials.
- Per-attempt application-stream request/response body byte counts, HTTP status, transport errors, duration, and retry information. Unavailable byte counts remain distinct from zero; these measurements exclude HTTP headers, TLS overhead, and packet retransmissions.

### Changed

- Session Replay recording, encoding, persistence, and upload implementation now resides in the optional Replay package. Applications using Replay must add that package when upgrading; ordinary RUM, Log, and Trace do not require it.
- When Replay is enabled but its component is missing, incompatible, or fails to load, the SDK reports a component diagnostic and continues other telemetry. WebView2 announces Replay only when the component is available.
- NuGet release packaging now validates and publishes the core, Diagnostics, and Session Replay packages at the same version, with real package consumers covering Replay availability and missing-component behavior.

## [0.1.0-alpha.8]

### Added

- Percentage sampling configuration for RUM Sessions, Error Sessions, Logs, Traces, and Session Replay through `float` values from `0` through `100`, including decimals. Existing `SampleRate` properties retain their deprecated `0`-through-`1` compatibility behavior.
- Automatic application version detection from entry application metadata when no version is configured, including executable version detection in the bundled Native runtime.
- Android-compatible `sdk_data_id` values for managed and bundled Native RUM and Log records.

### Changed

- Managed network state is cached to reduce repeated network discovery during event collection.
- Persistent caches are now isolated by application, intake URL, and credential. Existing unscoped queues are retained without automatic migration or upload.
- The bundled Native runtime now persists RUM and Log writes through a bounded in-memory queue and a dedicated worker, reducing caller-side disk I/O and upload churn. Explicit flush and shutdown provide a persistence barrier.

### Fixed

- Managed and bundled Native active Views now persist initial, periodic, and terminal updates while retaining their identity and sampling state.
- WinForms automatic View tracking now establishes and retains form ownership consistently.
- Automatic desktop Action names no longer include input control values.
- Managed and bundled Native cache leases now use recoverable instance ownership to prevent concurrent consumers from reclaiming live batches and to recover abandoned batches.
- The bundled Native runtime now preserves event context during concurrent identity updates and batch boundaries when telemetry contains line breaks.

## [0.1.0-alpha.7]

### Changed

- Intake request compression is now enabled by default; applications can still disable it through `CompressIntakeRequests`.

### Fixed

- Managed and bundled Native RUM and Log uploads now emit zlib-wrapped Deflate bodies compatible with `Content-Encoding: deflate` receivers.

## [0.1.0-alpha.6]

### Added

- Persistent anonymous user identifiers scoped by RUM application ID for unsigned RUM events and RUM-linked Logs, preserving identity across process restarts.
- The bundled Native runtime now records application launch Actions automatically and compresses RUM and Log intake uploads with Deflate.

### Fixed

- The bundled Native Session Replay runtime no longer uploads segments without an associated View ID.
- Native release validation now isolates Action lifecycle event counts from automatic application launch collection.

## [0.1.0-alpha.5]

This version was tagged but not published because its Native x64 release validation failed.

### Added

- Persistent anonymous user identifiers scoped by RUM application ID for unsigned RUM events and RUM-linked Logs, preserving identity across process restarts.
- The bundled Native runtime now records application launch Actions automatically and compresses RUM and Log intake uploads with Deflate.

### Fixed

- The bundled Native Session Replay runtime no longer uploads segments without an associated View ID.

## [0.1.0-alpha.4]

### Changed

- No SDK runtime behavior changes. NuGet release validation now excludes environment-dependent desktop UI runtime smoke tests from package gating while keeping them in branch and pull-request CI.

## [0.1.0-alpha.3]

### Added

- RUM, log, and resource data-modifier callbacks for changing existing tags and fields before caching.
- Optional HTTP request and response header collection with configurable sensitive-header redaction.
- SDK diagnostic reporting for local configuration and runtime troubleshooting.

### Changed

- Action tracking now applies frequency protection, explicit `needWait` completion, view-change completion, and a five-second maximum duration consistently across managed and native APIs.
- Windows crash, application-not-responding, and network failures now use the shared RUM error taxonomy and field layout.
- Privacy rules now run consistently after application data modifiers.

## [0.1.0-alpha.2]

### Added

- Automatic trace propagation, application launch tracking, and Logging intake support.
- Shared desktop sample configuration and expanded public API integration examples.
- Experimental Session Replay coverage across managed desktop and Electron samples.

### Changed

- Hardened solution-wide package, native runtime asset, and consumer validation.
- Expanded bounded cache, diagnostics, privacy, and upload configuration APIs.

## [0.1.0-alpha.1]

### Added

- Initial experimental release of the Guance Windows observability SDK.
- Managed APIs for RUM, distributed tracing, logging, upload scheduling, and bounded file caching.
- Native runtime assets for supported Windows architectures.
- WPF, WinForms, WinUI 3, WebView2, and Electron integration support.
- Opt-in experimental Session Replay, disabled by default.
