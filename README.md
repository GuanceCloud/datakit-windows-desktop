# Guance Windows SDK

[![NuGet version](https://img.shields.io/badge/dynamic/json?label=NuGet&color=orange&query=$.version&uri=https://static.guance.com/ft-sdk-package/badge/windows/nuget/version.json)](https://www.nuget.org/packages/Guance.Windows)
[![vcpkg version](https://img.shields.io/badge/dynamic/json?label=vcpkg&color=orange&query=$.version&uri=https://static.guance.com/ft-sdk-package/badge/windows/vcpkg/version.json)](https://github.com/GuanceCloud/gc-vcpkg-registry)
![.NET target frameworks](https://img.shields.io/badge/dynamic/json?label=.NET&color=blue&query=$.target_frameworks&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json)
![Windows support](https://img.shields.io/badge/dynamic/json?label=platform&color=lightgrey&query=$.windows&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json)
![Native runtime identifiers](https://img.shields.io/badge/dynamic/json?label=native&color=blue&query=$.native_rids&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json)
![Distribution channels](https://img.shields.io/badge/dynamic/json?label=distribution&color=blue&query=$.distribution&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json)

## Introduction

Guance Windows SDK provides real user monitoring, logging, HTTP trace correlation, and experimental Session Replay for Windows desktop applications. It supports managed .NET applications, native C/C++ applications, Qt 5.15 and Qt 6, WebView2, and Electron integrations.

## Compatibility

| Integration | Supported scope | Distribution |
| --- | --- | --- |
| .NET / C# | Windows 10+; `net6.0` and `net8.0`; WPF, WinForms, and WinUI 3 | `Guance.Windows` on NuGet |
| Native C/C++ | Windows 10+; C11 ABI and C++17 adapters; dynamic `x64-windows` vcpkg port | `guance-windows-native` in the GuanceCloud vcpkg registry |
| NuGet native runtime | `win-x64`, `win-x86`, and `win-arm64` assets used by the managed SDK | Included in `Guance.Windows` |
| Electron Full Mode | Electron application owns no existing Native SDK instance; Windows x64, x86, and ARM64 runtimes | `@cloudcare/electron-native-adapter` on npm |
| Electron Mixed Mode | C/C++ host owns the Native SDK; currently uses the dynamic `x64-windows` vcpkg port | vcpkg Native SDK plus npm adapter |

Application architecture, native import library, and DLL architecture must match. Session Replay is disabled by default and remains experimental.

### Optional Session Replay installation

Keep the existing `GuanceConfig.SessionReplay` settings and recording calls. To enable recording, install the matching optional component as well as the base SDK:

| Integration | Replay component |
| --- | --- |
| .NET | Add `Guance.Windows.SessionReplay` at the same version as `Guance.Windows`. |
| Native C/C++ | Install `guance-windows-native[replay]` and deploy `guance_windows_replay.dll` beside `guance_windows_native.dll`. |
| Electron Full Mode | Run `npx guance-electron-native --sdk-version <sdk-tag> --target win32-x64 --with-replay` during development or packaging, then stage the runtime with `stageWindowsRuntime()`. |
| Electron Mixed Mode | Install the Native `replay` feature in the host and deploy its DLL beside the host SDK. |

The base SDK continues to work if Replay is configured but its component is absent; the existing diagnostics channel reports the missing component. The optional component must match the base SDK version and architecture. Installing it does not enable Replay unless the application enables Replay in its existing configuration. Electron can also use `--replay-archive <path>` with a matching `.sha256` sidecar for an offline installation.

## Installation

Choose the package for the application technology stack. Pin a version validated by your application and follow the [Windows SDK Quick Start](https://docs.guance.com/en/real-user-monitoring/windows/quick-start/) for registry and initialization steps.

| Application | Package | Minimal installation entry point |
| --- | --- | --- |
| .NET / C# | `Guance.Windows` | `dotnet add package Guance.Windows --version <version>` |
| Native C/C++ | `guance-windows-native` | Configure the GuanceCloud vcpkg registry, then install the `x64-windows` port. |
| Electron | `@cloudcare/electron-native-adapter` | `npm install @cloudcare/electron-native-adapter@alpha` |

### Electron integration modes

Both Electron modes install the npm adapter. Full Mode downloads and starts its Native runtime; Mixed Mode connects to an SDK handle owned by the C/C++ application.

| Mode | Select with | Native SDK owner | User-provided configuration |
| --- | --- | --- | --- |
| Full Mode | `native.mode: "managed"` | Adapter-managed Bridge process | In Electron Main `native.settings`: `applicationId`, `service`, `environment`, `version`, and either `datakitUrl` or `datawayUrl` with `clientToken`. |
| Mixed Mode | `native.mode: "external"` | Application-owned C/C++ host | In [`guance_sdk_config_v2`](src/Guance.Windows.Native/include/guance_sdk.h): application identity and intake settings. Electron supplies only a matching `pipeName` when the shared default is not used. |

Keep the RUM application ID and intake credentials in the trusted Main/Native layer, not in the Renderer. See the Electron examples below for current initialization, preload, packaging, and lifecycle details.

## Sampling configuration

New sampling properties use `float` percentages in the inclusive range `0` through `100`; decimals such as `0.1` mean `0.1%`. The former `SampleRate` properties remain available for source compatibility, are deprecated, and continue to use fractions from `0` through `1`.

| Capability | Percentage property | Legacy fractional property | Default |
| --- | --- | --- | --- |
| RUM session | `GuanceConfig.SessionSamplingRate` | `GuanceConfig.SampleRate` | `100` |
| RUM error session | `GuanceConfig.SessionOnErrorSamplingRate` | `GuanceConfig.SessionErrorSampleRate` | `0` |
| Logs | `LogConfig.SamplingRate` | `LogConfig.SampleRate` | `100` |
| Traces | `TraceConfig.SamplingRate` | `TraceConfig.SampleRate` | `100` |
| Session Replay | `RumSessionReplayConfig.SamplingRate` | `RumSessionReplayConfig.SampleRate` | `100` |
| Session Replay on error | `RumSessionReplayConfig.OnErrorSamplingRate` | `RumSessionReplayConfig.OnErrorSampleRate` | `0` |

When both forms are assigned on one configuration object, the percentage property wins, including an explicit `0`. Invalid percentage values (`NaN`, infinity, or values outside `0` through `100`) are rejected instead of falling back to the legacy value. Internal sampling and wire fields remain fractions; the SDK performs the percentage conversion once.

```csharp
var config = new GuanceConfig
{
    RumAppId = "your-rum-application-id",
    SessionSamplingRate = 20.5f,
    SessionOnErrorSamplingRate = 100f,
    Logging = new LogConfig { SamplingRate = 50f },
    Trace = new TraceConfig { SamplingRate = 10f },
    SessionReplay = new RumSessionReplayConfig
    {
        SamplingRate = 5f,
        OnErrorSamplingRate = 100f,
    },
};
```

Native applications use the ABI-safe v2 structures and entry points. The original structures and functions retain their `0`-through-`1` fields and ABI.

```c
guance_sdk_config_v2 config;
guance_sdk_config_v2_init(&config);
config.rum_app_id = "your-rum-application-id";
config.datakit_url = "http://127.0.0.1:9529";
config.session_sampling_rate = 20.5f;

guance_sdk_handle sdk = guance_sdk_init_v2(&config);

guance_log_config_v2 logging;
guance_log_config_v2_init(&logging);
logging.enable_custom_log = 1;
logging.sampling_rate = 50.0f;
guance_log_configure_v2(sdk, &logging);
```

Electron Full Mode accepts the percentage settings `sessionSamplingRate`, `logSamplingRate`, `traceSamplingRate`, and `sessionReplaySamplingRate`. The npm adapter's corresponding `*SampleRate` settings remain supported with their previous fractional units. Legacy sample-app environment and JSON aliases keep their historical percentage-and-clamping behavior during migration.

## SDK package information

Browser and Electron telemetry can include the `sdk_pkg_info` tag as a JSON string:

| Event source | Example tag value |
| --- | --- |
| .NET WebView2 Browser SDK | `{"web":"3.3.5"}` |
| Electron host after the adapter connects | `{"electron":"0.1.0-alpha.5"}` |
| Electron Browser SDK, Full or Mixed Mode | `{"electron":"0.1.0-alpha.5","web":"3.3.5"}` |

`electron` is the installed `@cloudcare/electron-native-adapter` package version. `web` comes from the current Browser event's SDK version; it is omitted when unavailable. The event's `sdk_name` and `sdk_version` continue to identify the Windows host SDK. Plain .NET and Native events omit `sdk_pkg_info` when no Electron or Browser version applies. This tag does not include `agent`, `native`, or `replay` entries and does not change Session Replay uploads.

## Official documentation

- [Quick Start](https://docs.guance.com/en/real-user-monitoring/windows/quick-start/): choose a package and complete the first verified upload.
- [Windows Application Integration](https://docs.guance.com/en/real-user-monitoring/windows/app-access/): supported capabilities and integration entry points.
- [RUM Configuration](https://docs.guance.com/en/real-user-monitoring/windows/config-rum/): sampling, collection boundaries, and Session Replay.
- [Troubleshooting](https://docs.guance.com/en/real-user-monitoring/windows/app-troubleshooting/): configuration validation, loading, reporting, and lifecycle issues.

## Examples

- [.NET WPF](samples/WpfSample/)
- [.NET WinForms](samples/WinFormsSample/)
- [.NET WinUI 3](samples/WinUI3Sample/)
- [Native C console](samples/NativeConsoleSample/)
- [Electron sample](samples/ElectronSample/)
- [Electron Full Mode acceptance fixture](tests/ElectronVcpkgConsumer/FullMode/)
- [Electron Mixed Mode acceptance fixture](tests/ElectronVcpkgConsumer/MixedMode/)

## License

Licensed under the [Apache License 2.0](LICENSE).
