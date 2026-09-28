[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$testRoot = Join-Path ([IO.Path]::GetTempPath()) ('electron-runtime-pack-' + [Guid]::NewGuid().ToString('N'))
$build = Join-Path $testRoot 'build'
New-Item -ItemType Directory -Path $build -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'pack-electron-runtime.ps1') -Destination $build
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'resolve-release-tag.ps1') -Destination $build
$pack = Join-Path $build 'pack-electron-runtime.ps1'
# Synthetic producer isolates archive naming/layout/cleanup from native compilation.
$exporter = @'
param($OutputDirectory, $SdkVersion, $TargetArch, [switch]$ReplaySupplement, [switch]$AllowDirty, [switch]$RequireSignature, [scriptblock]$SignFile)
if ($RequireSignature) { throw 'signature fixture failure' }
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$names = if ($ReplaySupplement) { @('guance_windows_replay.dll', 'LICENSE') }
    else { @('guance_windows_electron_bridge.exe', 'guance_windows_native.dll', 'LICENSE') }
foreach ($name in $names) {
    [IO.File]::WriteAllText((Join-Path $OutputDirectory $name), 'synthetic fixture')
}
$manifest = if ($ReplaySupplement) { 'replay-manifest.json' } else { 'runtime-manifest.json' }
[IO.File]::WriteAllText((Join-Path $OutputDirectory $manifest), ('{"sdkVersion":"' + $SdkVersion + '","arch":"' + $TargetArch + '"}'))
'@
[IO.File]::WriteAllText((Join-Path $build 'export-electron-runtime.ps1'), $exporter)
function Assert-Rejected([scriptblock]$Action, [string]$Expected) {
    try { & $Action | Out-Null } catch {
        if ($_.Exception.Message -match $Expected) { return }
        throw
    }
    throw "Expected failure: $Expected"
}
try {
    foreach ($arch in @('x64', 'x86', 'arm64')) {
        $output = Join-Path $testRoot "output with spaces $arch"
        & $pack -OutputDirectory $output -SdkVersion '0.1.0-alpha.7' -TargetArch $arch -AllowDirty | Out-Null
        $name = "guance-electron-runtime-0.1.0-alpha.7-win32-$arch.tar.gz"
        $archive = Join-Path $output $name
        $expected = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant() + "  $name`n"
        if ([IO.File]::ReadAllText(($archive + '.sha256')) -cne $expected) { throw 'Checksum mismatch' }
        $entries = @(& tar.exe -tzf $archive)
        if ($LASTEXITCODE -ne 0 -or $entries.Count -ne 5 -or $entries -cnotcontains 'runtime/runtime-manifest.json') {
            throw 'Archive must contain exactly runtime/ and its four files'
        }
        $manifest = (& tar.exe -xOf $archive runtime/runtime-manifest.json) | ConvertFrom-Json
        if ($LASTEXITCODE -ne 0 -or $manifest.arch -cne $arch) { throw 'Target architecture was not forwarded to exporter' }
        Assert-Rejected { & $pack -OutputDirectory $output -SdkVersion '0.1.0' } 'must be empty'
        $replayOutput = Join-Path $testRoot "replay with spaces $arch"
        & $pack -OutputDirectory $replayOutput -SdkVersion '0.1.0-alpha.7' -TargetArch $arch -ReplaySupplement -AllowDirty | Out-Null
        $replayName = "guance-electron-replay-0.1.0-alpha.7-win32-$arch.tar.gz"
        $replayArchive = Join-Path $replayOutput $replayName
        $replayEntries = @(& tar.exe -tzf $replayArchive)
        if ($LASTEXITCODE -ne 0 -or $replayEntries.Count -ne 4 -or
            $replayEntries -cnotcontains 'runtime/replay-manifest.json' -or
            $replayEntries -cnotcontains 'runtime/guance_windows_replay.dll') {
            throw 'Replay supplement archive layout is incorrect'
        }
    }
    Assert-Rejected { & $pack -OutputDirectory (Join-Path $testRoot 'bad') -SdkVersion '0.1.0-alpha.0' } 'Unsupported SDK version'
    Assert-Rejected { & $pack -OutputDirectory (Join-Path $testRoot 'nuget') -ReleaseTag 'nuget_0.1.0-alpha.7' } "not the expected 'vcpkg' stream"
    $failedOutput = Join-Path $testRoot 'failed'
    Assert-Rejected { & $pack -OutputDirectory $failedOutput -SdkVersion '0.1.0' -RequireSignature } 'signature fixture failure'
    if (@(Get-ChildItem -LiteralPath $failedOutput -Force).Count -ne 0) { throw 'Failed pack left partial artifacts' }
    Write-Output 'PASS runtime and Replay supplement pack: derived filenames, spaces, archive layout, checksums, invalid version, overwrite rejection, signing failure cleanup.'
} finally {
    $resolvedTestRoot = [IO.Path]::GetFullPath($testRoot)
    $tempPrefix = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\') + '\'
    if (-not $resolvedTestRoot.StartsWith($tempPrefix, [StringComparison]::OrdinalIgnoreCase)) { throw 'Unsafe test cleanup path' }
    Remove-Item -LiteralPath $resolvedTestRoot -Recurse -Force
}
