# guance-windows-native Port Template

This directory is the source-owned template for the `guance-windows-native`
port in `GuanceCloud/gc-vcpkg-registry`. Render the template files before
copying them into the registry.

Jenkins must:

1. Check out the exact `vcpkg_<version>` source tag.
2. Calculate the GitHub source archive SHA-512.
3. Run `build/prepare-vcpkg-registry-port.ps1` with the tag, SHA-512, and a
   temporary output directory.
4. Copy the generated `vcpkg.json`, `portfile.cmake`, and `usage` files into
   `ports/guance-windows-native` in the registry checkout.
5. Run the registry's normal version-database update and validation process.

The preparation script rejects unsupported tags and verifies the native
changelog before rendering. The port is dynamic x64-windows only. Session
Replay is experimental and runtime opt-in: `guance-windows-native[replay]`
installs the matching `guance_windows_replay.dll` beside the base DLL, while
the default port omits it. SQLite is not a default dependency.
The `electron-bridge` feature is deprecated and retained for one transition cycle.
New Full Mode consumers use the npm adapter with a base runtime and an optional
Replay supplement installed explicitly during development or packaging;
Mixed Mode continues to install the native SDK through vcpkg. Future feature
removal requires a separate breaking release. The legacy feature installs only the Full Mode Bridge EXE and its
adjacent runtime dependency under `tools/guance-windows-native`. Electron
applications install `@cloudcare/electron-native-adapter` separately with npm
for both Full Mode and Mixed Mode. The vcpkg port does not install JavaScript
files.
