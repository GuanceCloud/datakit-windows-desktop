# Guance Windows SDK

[![NuGet version](https://img.shields.io/badge/dynamic/json?label=NuGet&color=orange&query=$.version&uri=https://static.guance.com/ft-sdk-package/badge/windows/nuget/version.json)](https://www.nuget.org/packages/Guance.Windows)
[![vcpkg version](https://img.shields.io/badge/dynamic/json?label=vcpkg&color=orange&query=$.version&uri=https://static.guance.com/ft-sdk-package/badge/windows/vcpkg/version.json)](https://github.com/GuanceCloud/gc-vcpkg-registry)
![.NET target frameworks](https://img.shields.io/badge/dynamic/json?label=.NET&color=blue&query=$.target_frameworks&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json)
![Windows support](https://img.shields.io/badge/dynamic/json?label=platform&color=lightgrey&query=$.windows&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json)
![Native runtime identifiers](https://img.shields.io/badge/dynamic/json?label=native&color=blue&query=$.native_rids&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json)
![Distribution channels](https://img.shields.io/badge/dynamic/json?label=distribution&color=blue&query=$.distribution&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json)

## Introduction

Guance Windows SDK provides real user monitoring, logging, HTTP trace correlation, and experimental Session Replay for Windows desktop applications. It supports managed .NET applications, native C/C++ applications, WebView2, and Electron integrations.

## Compatibility

| Integration | Supported scope | Distribution |
| --- | --- | --- |
| .NET / C# | Windows 10+; `net6.0` and `net8.0`; WPF, WinForms, and WinUI 3 | `Guance.Windows` on NuGet |
| Native C/C++ | Windows 10+; C11 ABI and C++17 adapters; dynamic `x64-windows` vcpkg port | `guance-windows-native` in the GuanceCloud vcpkg registry |
| NuGet native runtime | `win-x64`, `win-x86`, and `win-arm64` assets used by the managed SDK | Included in `Guance.Windows` |
| Electron Full Mode | Electron application owns no existing Native SDK instance; Windows x64, x86, and ARM64 runtimes | `@cloudcare/electron-native-adapter` on npm |
| Electron Mixed Mode | C/C++ host owns the Native SDK; currently uses the dynamic `x64-windows` vcpkg port | vcpkg Native SDK plus npm adapter |

Application architecture, native import library, and DLL architecture must match. Session Replay is disabled by default and remains experimental.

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
| Mixed Mode | `native.mode: "external"` | Application-owned C/C++ host | In [`guance_sdk_config`](src/Guance.Windows.Native/include/guance_sdk.h): application identity and intake settings. Electron supplies only a matching `pipeName` when the shared default is not used. |

Keep the RUM application ID and intake credentials in the trusted Main/Native layer, not in the Renderer. See the Electron examples below for current initialization, preload, packaging, and lifecycle details.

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
