# Guance Windows SDK

![](https://img.shields.io/badge/dynamic/json?label=NuGet&color=orange&query=$.version&uri=https://static.guance.com/ft-sdk-package/badge/windows/nuget/version.json&link=https://www.nuget.org/packages/Guance.Windows) ![](https://img.shields.io/badge/dynamic/json?label=vcpkg&color=orange&query=$.version&uri=https://static.guance.com/ft-sdk-package/badge/windows/vcpkg/version.json&link=https://github.com/GuanceCloud/gc-vcpkg-registry) ![](https://img.shields.io/badge/dynamic/json?label=.NET&color=blue&query=$.target_frameworks&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json) ![](https://img.shields.io/badge/dynamic/json?label=platform&color=lightgrey&query=$.windows&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json) ![](https://img.shields.io/badge/dynamic/json?label=native&color=blue&query=$.native_rids&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json) ![](https://img.shields.io/badge/dynamic/json?label=distribution&color=blue&query=$.distribution&uri=https://static.guance.com/ft-sdk-package/badge/windows/info.json)

## Introduction

Guance Windows SDK provides real user monitoring, logging, and trace correlation for Windows desktop applications. It supports .NET/C# applications targeting .NET 6 or .NET 8 and native C/C++ applications on Windows 10 and later. Native runtime assets are available for win-x64, win-x86, and win-arm64, with distribution through NuGet and vcpkg.

## Example

Electron Full Mode obtains the Windows x64/x86/arm64 Bridge EXE and Native DLL through
the single `@cloudcare/electron-native-adapter` npm package. Its postinstall downloads
the runtime from this SDK's GitHub Release; the npm package contains JavaScript only.
The [Full Mode acceptance fixture](tests/ElectronVcpkgConsumer/FullMode/) consumes
real local tarballs without vcpkg. The folder name is retained for existing links.
Mixed Mode continues to use vcpkg; its legacy `electron-bridge` feature is
deprecated but retained during migration. No npm version has been published by
this change.

## Electron runtime Release assets

[electron-runtime.yml](.github/workflows/electron-runtime.yml) builds Release x64, x86, and arm64 in parallel,
runs native tests on x64 and packaging/publication tests, and uploads these six files to the SDK's GitHub Release:

```text
guance-electron-runtime-<version>-win32-x64.tar.gz
guance-electron-runtime-<version>-win32-x64.tar.gz.sha256
guance-electron-runtime-<version>-win32-x86.tar.gz
guance-electron-runtime-<version>-win32-x86.tar.gz.sha256
guance-electron-runtime-<version>-win32-arm64.tar.gz
guance-electron-runtime-<version>-win32-arm64.tar.gz.sha256
```

The publication job waits for all three builds and verifies every archive/checksum pair before publication. Node/Electron `ia32` uses the `x86` asset; other targets use their matching names. Cross-compilation and PE checks do not replace execution acceptance on each target architecture.

Each archive contains `runtime/` with the Bridge EXE, Native DLL,
`runtime-manifest.json`, and LICENSE. The manifest records the SDK version, source
commit, PE file hashes and CRT prerequisites. Builds currently use unsigned binaries;
the exporter supports signing before hashing when a signing service is configured.

- Pushing `vcpkg_<version>` triggers this independent native SDK workflow.
  Existing NuGet publishing and Jenkins vcpkg registry updates keep their own flows.
- The **Run workflow** action accepts an existing `vcpkg_<version>` as `sdk_tag`.
  NuGet tags do not trigger this workflow and are rejected by runtime packing and publication.
  The tag must contain
  the workflow's build/publication scripts and an exact corresponding SDK changelog
  entry. It is checked out and verified against the remote tag before publication.
- Pull requests affecting the runtime only build, test and archive Actions artifacts;
  they never publish a Release. Publication is restricted to
  `GuanceCloud/datakit-windows-desktop`.
- Only the publication job receives `contents: write`; it uses the built-in
  `GITHUB_TOKEN`. No new PAT or npm/NuGet credential is needed for this workflow.
- A new Release stays draft until all six files pass integrity checks. Alpha/beta tags
  produce prereleases. This workflow does not change the repository's latest Release.
  Existing published Release notes and metadata remain intact.
- Retries reuse identical assets and upload missing files. Different bytes under the
  same filename fail rather than overwrite. For an upload failure, use **Re-run failed
  jobs** to reuse the original build artifact; rebuilding may generate different bytes.
  An unrelated existing draft is left untouched and requires manual coordination.
- After publication, the workflow downloads all six files from public Release URLs
  without credentials and checks SHA-256. Failed download verification can be retried
  without re-uploading matching assets.

The adapter preserves the full tag in the URL and derives the filename from its
version suffix. For example, `vcpkg_0.1.0-alpha.7` maps to the filename containing
`0.1.0-alpha.7`; the npm version is independent. That example is a naming rule, not
a claim that an older tag already includes these assets.

Local packaging and publication protocol tests:

```powershell
./build/test-electron-runtime-pack.ps1
node --test build/test-publish-electron-runtime.cjs
./build/pack-electron-runtime.ps1 -SdkVersion 0.1.0 -TargetArch arm64 -AllowDirty -OutputDirectory artifacts/electron-local-arm64
```

The Node tests mock GitHub writes and public downloads; they do not publish.
Actual workflow publication starts only after this change is pushed and a supported
tag event or manual run is triggered. See the [GitHub Release asset API](https://docs.github.com/en/rest/releases/assets)
for the integrity metadata and download API used by the publisher.

[Guance Windows SDK Samples](https://github.com/GuanceCloud/datakit-windows-desktop/tree/main/samples)

## Documentation

[Documentation Center](https://docs.guance.com/real-user-monitoring/windows/app-access/)
