[CmdletBinding()]
param(
    [ValidateSet("x64", "x86", "arm64")]
    [string]$TargetArch = "x64",

    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",

    [string]$SdkVersion,

    [switch]$SkipTests,

    [switch]$BuildDiagnostics,

    [switch]$BuildReplay,

    [ValidateRange(1, 64)]
    [int]$BuildJobs = 2
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

. (Join-Path $PSScriptRoot "common-tools.ps1")
Repair-ProcessPath

$repositoryRoot = Split-Path -Parent $PSScriptRoot
$sourceDirectory = Join-Path $repositoryRoot "src\Guance.Windows.Native"
$buildDirectory = Join-Path $repositoryRoot ".build\native-$TargetArch"

$cmake = Resolve-CMakeExecutable

$generatorArch = switch ($TargetArch) {
    "x64" { "x64" }
    "x86" { "Win32" }
    "arm64" { "ARM64" }
}
$buildTests = if ($SkipTests -or $TargetArch -cne "x64") { "OFF" } else { "ON" }
$diagnosticsBuildOption = if ($BuildDiagnostics) { "ON" } else { "OFF" }
$replayBuildOption = if ($BuildReplay) { "ON" } else { "OFF" }

if (-not [string]::IsNullOrWhiteSpace($SdkVersion) -and
    $SdkVersion -cnotmatch "^(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)(?:-(?:alpha|beta)\.(?:[1-9][0-9]*))?$") {
    throw "SdkVersion '$SdkVersion' is not a supported release version."
}

$configureArguments = @(
    "-S", $sourceDirectory,
    "-B", $buildDirectory,
    "-G", "Visual Studio 17 2022",
    "-A", $generatorArch,
    "-DBUILD_SHARED_LIBS=ON",
    "-DBUILD_TESTING=$buildTests",
    "-DGUANCE_WINDOWS_NATIVE_BUILD_DIAGNOSTICS=$diagnosticsBuildOption",
    "-DGUANCE_WINDOWS_NATIVE_BUILD_REPLAY=$replayBuildOption",
    "-DGUANCE_WINDOWS_NATIVE_BUILD_ELECTRON_BRIDGE=ON",
    "-DGUANCE_WINDOWS_NATIVE_STAGE_RUNTIME=ON",
    "-DGUANCE_WINDOWS_NATIVE_RUNTIME_ARCH=$TargetArch"
)
if (-not [string]::IsNullOrWhiteSpace($SdkVersion)) {
    $configureArguments += "-DGUANCE_WINDOWS_NATIVE_SDK_VERSION=$SdkVersion"
} else {
    $configureArguments += "-UGUANCE_WINDOWS_NATIVE_SDK_VERSION"
}

& $cmake @configureArguments
if ($LASTEXITCODE -ne 0) {
    throw "CMake configure failed for $TargetArch."
}

# All configurations stage into the same runtime directory. Force the selected
# configuration to relink its generated binaries, so a prior Debug build cannot
# be exported as Release (or vice versa) by an incremental build.
$stagedRuntime = Join-Path $sourceDirectory "bin\win-$TargetArch"
$stagedNames = @('guance_windows_native.dll', 'guance_windows_electron_bridge.exe')
if ($BuildReplay) { $stagedNames += 'guance_windows_replay.dll' }
if ($BuildDiagnostics) { $stagedNames += 'guance_windows_diagnostics.dll' }
foreach ($stagedName in $stagedNames) {
    $stagedFile = Join-Path $stagedRuntime $stagedName
    if (Test-Path -LiteralPath $stagedFile -PathType Leaf) {
        Remove-Item -LiteralPath $stagedFile -Force
    }
}

& $cmake --build $buildDirectory --config $Configuration --parallel $BuildJobs
if ($LASTEXITCODE -ne 0) {
    throw "CMake build failed for $TargetArch."
}

if ($buildTests -ceq "ON") {
    & $cmake --build $buildDirectory --config $Configuration --target RUN_TESTS
    if ($LASTEXITCODE -ne 0) {
        throw "Native tests failed for $TargetArch."
    }
}

$runtime = Join-Path $sourceDirectory "bin\win-$TargetArch\guance_windows_native.dll"
if (-not (Test-Path -LiteralPath $runtime -PathType Leaf)) {
    throw "Expected native runtime was not staged: $runtime"
}
$bridge = Join-Path $sourceDirectory "bin\win-$TargetArch\guance_windows_electron_bridge.exe"
if (-not (Test-Path -LiteralPath $bridge -PathType Leaf)) {
    throw "Expected Electron bridge was not staged: $bridge"
}
if ($BuildDiagnostics) {
    $diagnostics = Join-Path $sourceDirectory "bin\win-$TargetArch\guance_windows_diagnostics.dll"
    if (-not (Test-Path -LiteralPath $diagnostics -PathType Leaf)) {
        throw "Expected optional diagnostics runtime was not staged: $diagnostics"
    }
}
if ($BuildReplay) {
    $replay = Join-Path $sourceDirectory "bin\win-$TargetArch\guance_windows_replay.dll"
    if (-not (Test-Path -LiteralPath $replay -PathType Leaf)) {
        throw "Expected optional Replay runtime was not staged: $replay"
    }
}

Write-Output "Native $TargetArch build validation passed."
