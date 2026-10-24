# Guance.Windows.SessionReplay Changelog

All notable changes to the optional `Guance.Windows.SessionReplay` NuGet package are recorded here.

## [0.1.0-alpha.11]

### Changed

- Updated the exact-version core dependency to `Guance.Windows` `0.1.0-alpha.11`.
- Pending Replay encoding and upload work now participates in the core SDK's upload queue diagnostics.

## [0.1.0-alpha.10]

This version was tagged but not published because the core SDK's Native CI validation failed. The corrected release is `0.1.0-alpha.11`.

## [0.1.0-alpha.9]

### Added

- Initial optional package containing managed Replay recording, encoding, persistence, and upload implementation, with an exact-version dependency on `Guance.Windows`.
- Existing Replay configuration, recording, and privacy APIs remain in the core SDK. Installation does not enable Replay; consumers explicitly enable configuration and recording. Replay remains experimental.
- Replay follows the core SDK's Session association, sampling, and privacy configuration. If the component is unavailable, the core reports a diagnostic and continues other telemetry.
- Managed Replay delivery only; the package does not contain the Native Replay DLL used by C/C++ and Electron hosts.
