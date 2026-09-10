# Guance Windows SDK

![](https://img.shields.io/badge/dynamic/json?label=NuGet&color=orange&query=$.version&uri=https://static.guance.com/ft-sdk-package/badge/windows/nuget/version.json&link=https://www.nuget.org/packages/Guance.Windows) ![](https://img.shields.io/badge/dynamic/json?label=vcpkg&color=orange&query=$.version&uri=https://static.guance.com/ft-sdk-package/badge/windows/vcpkg/version.json&link=https://github.com/GuanceCloud/gc-vcpkg-registry) ![](https://img.shields.io/badge/dynamic/json?label=.NET&color=blue&query=$.target_frameworks&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json) ![](https://img.shields.io/badge/dynamic/json?label=platform&color=lightgrey&query=$.windows&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json) ![](https://img.shields.io/badge/dynamic/json?label=native&color=blue&query=$.native_rids&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json) ![](https://img.shields.io/badge/dynamic/json?label=distribution&color=blue&query=$.distribution&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json)

## Introduction

Guance Windows SDK provides real user monitoring, logging, and trace correlation for Windows desktop applications. It supports .NET/C# applications targeting .NET 6 or .NET 8 and native C/C++ applications on Windows 10 and later. Native runtime assets are available for win-x64, win-x86, and win-arm64, with distribution through NuGet and vcpkg.

## Example

Electron Full Mode now obtains the Windows x64 Bridge EXE and Native DLL through
the single `@cloudcare/electron-native-adapter` npm package, which bundles both binaries.
The [Full Mode acceptance fixture](tests/ElectronVcpkgConsumer/FullMode/) consumes
real local tarballs without vcpkg. The folder name is retained for existing links.
Mixed Mode continues to use vcpkg; its legacy `electron-bridge` feature is
deprecated but retained during migration. No npm version has been published by
this change. See `build/test-electron-npm.ps1` for the local export/pack/verify chain.

[Guance Windows SDK Samples](https://github.com/GuanceCloud/datakit-windows-desktop/tree/main/samples)

## Documentation

[Documentation Center](https://docs.guance.com/real-user-monitoring/windows/app-access/)
