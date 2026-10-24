# Electron consumer acceptance

| Project | Distribution | SDK owner |
| --- | --- | --- |
| [FullMode](FullMode/) | Single npm tarball with bundled win32-x64 runtime | Bridge EXE |
| [MixedMode](MixedMode/) | vcpkg Native SDK plus npm adapter | Application C++ host |

FullMode's historical folder name is retained for links. It now has no vcpkg
manifest or native install script. See its README for export, tarball install,
default runtime, Electron and ASAR packaging verification. Its isolated npm
verifier installs the tarball offline with an empty cache and also verifies that
`--omit=optional` leaves the bundled runtime available.

MixedMode keeps its existing vcpkg manifest, local overlay, named pipe protocol
and native ownership. Its development adapter file dependency is unchanged.
For migrated-adapter regression testing, install the generated main tarball with
npm install --no-save --package-lock=false --omit=optional <main.tgz>.
No JavaScript belongs in a vcpkg installation.

Both fixtures use Electron 43.4.0. ELECTRON_COMPAT_EXECUTABLE selects the
Electron 22.3.27 executable from samples/ElectronSample for additional coverage.
Passing on modern Windows does not verify Windows 7/8/8.1 or macOS native execution.
These tests do not publish packages, update registries or create release tags.
