# Qt sample

This directory contains both supported ownership modes:

- `guance_qt_standalone`: `guance::qt::Sdk` creates, flushes, and destroys the Native SDK Handle.
- `guance_qt_mixed`: application C++ creates the Handle, the Qt adapter borrows it, and direct C++ plus Qt events share one Session and Replay timeline.

Both executables show the same **Replay privacy** form. Edit the public and masked inputs using sample text. In Session Replay, the public input stays readable, the masked input displays asterisks, and the hidden container becomes a single placeholder. The running app displays all three values. See [the per-control calls](replay_privacy_example.hpp).

Install `guance-windows-native[qt-adapter,replay]`, then configure this directory with the same vcpkg toolchain. These samples enable Replay, so deploy the matching `guance_windows_replay.dll` beside `guance_windows_native.dll`. When building the SDK from source, set `GUANCE_WINDOWS_NATIVE_BUILD_REPLAY=ON`. Omit the `replay` feature when only RUM, Log, and Trace are needed.

```powershell
cmake -S samples/QtSample -B .build/qt-samples `
  -DCMAKE_TOOLCHAIN_FILE=<vcpkg-root>/scripts/buildsystems/vcpkg.cmake
cmake --build .build/qt-samples --config Release
```

Set `GUANCE_RUM_APP_ID` and either `GUANCE_RUM_DATAKIT_URL`, or both `GUANCE_RUM_DATAWAY_URL` and `GUANCE_RUM_CLIENT_TOKEN`, before running a sample.
