# Electron Local npm and vcpkg Native Consumer Acceptance

These are two independent Electron RUM acceptance fixtures for the installed
vcpkg package boundary. They live under `tests` because they verify packaged
artifacts from this repository; they are not versioned application samples.
Choose one SDK ownership model and verify that project on its own. Do not
combine their Main Process or native lifecycle code.

| Project | Data path | SDK owner | Native vcpkg feature |
| --- | --- | --- | --- |
| [`FullMode`](./FullMode/) | Renderer -> Preload -> Main -> Bridge EXE -> Native SDK | `guance_windows_electron_bridge.exe` | `electron-bridge` |
| [`MixedMode`](./MixedMode/) | Renderer -> Preload -> Main -> named pipe -> application native process | Existing application `guance_sdk_handle` | None |

Both projects install `@cloudcare/electron-native-adapter` from the sibling
`ft-sdk-electron-native-adapter` repository through an npm `file:` dependency. They do
not load JavaScript from the vcpkg installation or copy the private JSON,
line-protocol, handshake, retry, or named-pipe implementation.

The public npm entries are:

```text
@cloudcare/electron-native-adapter
@cloudcare/electron-native-adapter/preload/standalone
@cloudcare/electron-native-adapter/preload/install
```

Files under the package's `internal` directory belong to the SDK and are not application
integration points.

## Electron compatibility

Both fixtures pin Electron `43.4.0` for modern Windows coverage. The shared
adapter also preserves Electron `22.3.27` for Windows 7 SP1 through Windows 11;
`samples/ElectronSample` pins that legacy baseline. Development tools still
require Node.js `>=22.12`. Intermediate Electron majors are not yet validated.

After installing both fixtures and building the Mixed Mode host and preload,
run the default `npm run verify:electron` in each fixture for Electron 43.
To run the same Renderer -> Preload -> Main -> Native checks with Electron 22,
install the ElectronSample dependencies and runtime, then run from this directory:

```powershell
$env:ELECTRON_COMPAT_EXECUTABLE = (Resolve-Path ../../samples/ElectronSample/node_modules/electron/dist/electron.exe).Path
try {
    node FullMode/scripts/verify-electron.cjs
    if ($LASTEXITCODE -ne 0) { throw "Electron 22 Full Mode verification failed" }
    node MixedMode/scripts/verify-electron.cjs
    if ($LASTEXITCODE -ne 0) { throw "Electron 22 Mixed Mode verification failed" }
} finally {
    Remove-Item Env:ELECTRON_COMPAT_EXECUTABLE
}
```

Electron 22 no longer receives upstream security updates. Passing these checks
on modern Windows validates the Electron runtime paths; Windows 7 SP1, 8, and
8.1 still require OS-specific acceptance runs.

The install scripts build a local overlay port from the current source tree and
label it with the development-only version `0.0.0`. The fixture manifests do
not declare a minimum published SDK version or consult the Guance registry.
This prevents a successful worktree build from being mistaken for verification
of a published release.

These fixtures do not create a tag, update a registry, publish a package, or
verify any published package version. The local npm package remains private so
an accidental `npm publish` is rejected. A future published-package smoke test
must replace the `file:` dependency with an exact npm version and use an exact
vcpkg registry version and baseline without setting
`GUANCE_WINDOWS_NATIVE_SOURCE_PATH`.

The `scripts/verify-*.cjs` files and Mixed Mode `scripts/start.ps1` are
acceptance helpers, not production application requirements.

Browser Session Replay remains experimental and is disabled by default. Both
projects expose the Browser RUM `records` capability and start Browser Replay
only when the Native SDK/Bridge configuration enables Replay. When disabled,
the adapter exposes no `records` capability and rejects any
`session_replay` envelope that bypasses that capability check.
