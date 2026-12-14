# Repository Agent Guidance

## Qt Session Replay reports

- Maintain the complete Qt control comparison report at `docs/qt-replay/index.html` alongside its Markdown, JSON and CSV exports. For each acceptance round, update the current report and follow its README to archive a dated snapshot with evidence.

## Main Branch Safety

- Do not proactively modify files, create commits, push changes, or create tags while checked out on `main` unless the user explicitly requests work on `main`.
- When changes are requested while `main` is checked out and the user has not explicitly requested direct work on `main`, create or switch to an appropriate feature branch before making changes.

## Release Tags

- NuGet and vcpkg use independent release streams and independent version histories.
- NuGet release tags use `nuget_<version>`, for example `nuget_0.1.0-alpha.1`.
- vcpkg release tags use `vcpkg_<version>`, for example `vcpkg_0.1.0-alpha.1`.
- The version is the tag suffix after `nuget_` or `vcpkg_`. Do not add a `v` prefix.
- Only these version forms are supported:
  - Alpha: `X.Y.Z-alpha.N`, for example `0.1.0-alpha.1`.
  - Beta: `X.Y.Z-beta.N`, for example `0.1.0-beta.1`.
  - Stable: `X.Y.Z`, for example `0.1.0`.
- `X`, `Y`, and `Z` are non-negative integers without leading zeroes. `N` is a positive integer without leading zeroes.
- Do not use other prerelease labels, build metadata, four-part versions, or reuse a tag in the same release stream, except when retrying a failed CI publication as described below.
- Every release version must have an exact heading in the corresponding package changelog.
- NuGet release packaging must pass the tag to `build\pack.ps1 -ReleaseTag <tag>`.
- vcpkg port preparation must pass the tag to `build\prepare-vcpkg-registry-port.ps1 -ReleaseTag <tag>`.
- NuGet Trusted Publishing is owned by `.github/workflows/ci.yml` and the `nuget-release` GitHub Environment. Only `nuget_*` tags may trigger it.
- `vcpkg_*` tags must not trigger NuGet packaging or publishing. Jenkins owns the custom registry update for `GuanceCloud/gc-vcpkg-registry`.
- If CI publication for a release tag fails, the same tag may be deleted and recreated/re-pushed to retry that publication.
- Do not create a release tag or publish a NuGet package unless the user explicitly requests the release.
