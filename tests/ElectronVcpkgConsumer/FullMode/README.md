# Electron npm Full Mode acceptance

This fixture installs real main and win32-x64 runtime tarballs. Its historical
directory name is retained for existing links; it does not use vcpkg or compile C++.
The Bridge EXE owns SDK initialization and shutdown. Mixed Mode remains in the
sibling directory and uses vcpkg.

Requirements: Windows x64, Node 22.12+ for development, and Microsoft Visual C++
v14 x64 Redistributable plus Windows Universal CRT. No certificate is needed for
local verification. Target OS coverage is separate from Electron version coverage.

From the Windows SDK root:

```powershell
./build/test-electron-npm.ps1 -AdapterDirectory ../electron-npm-adapter -NpmVersion 0.0.0-local.1 -OutputDirectory artifacts/npm-run -AllowDirty
./build/install-electron-npm-tarballs.ps1 -MainTarball artifacts/npm-run/packages/cloudcare-electron-native-adapter-0.0.0-local.1.tgz -PlatformTarball artifacts/npm-run/packages/cloudcare-electron-native-adapter-win32-x64-0.0.0-local.1.tgz
cd tests/ElectronVcpkgConsumer/FullMode
npm install --ignore-scripts
npm run check
npm run verify:native
npm run verify:electron
npm run package:win
$env:ELECTRON_PACKAGED_EXECUTABLE = "$PWD/release/ElectronNpmFullMode-win32-x64/ElectronNpmFullMode.exe"
node scripts/verify-electron.cjs
Remove-Item Env:ELECTRON_PACKAGED_EXECUTABLE
```

The build producer needs Visual Studio/CMake. The tarball consumer does not.
The orchestrator's independent verifier installs only the main tarball using a
read-only local npm registry to test exact optional dependency resolution.
This fixture installs both tarballs explicitly because neither version is
published yet; it must not be described as public-registry acceptance.

Both bootstrap(managed) and startFullMode() work without a directory.
The fixture uses startFullMode(); the isolated verifier covers both.
Package resources/native is outside app.asar and contains EXE, DLL and manifest.
Move/copy the complete packaged application elsewhere to verify independence
from source checkout and vcpkg paths. Set ELECTRON_COMPAT_EXECUTABLE to an
Electron 22.3.27 executable to repeat unpackaged renderer acceptance.

For interactive runs set GUANCE_RUM_APP_ID and GUANCE_RUM_DATAKIT_URL (default
http://127.0.0.1:9529), then npm start. Optional GUANCE_RUM_SERVICE,
GUANCE_RUM_ENV, GUANCE_RUM_SESSION_REPLAY_ENABLED and
GUANCE_RUM_REPLAY_PRIVACY_LEVEL configure the native owner.
Smoke tests use local-only test settings and assert renderer events reach the
native SDK queue. They do not verify a remote ingestion service.
