[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$AdapterDirectory,
    [Parameter(Mandatory = $true)][string]$NpmVersion,
    [Parameter(Mandatory = $true)][string]$SdkVersion,
    [Parameter(Mandatory = $true)][string]$OutputDirectory,
    [switch]$AllowDirty,
    [scriptblock]$SignFile,
    [switch]$RequireSignature
)
$ErrorActionPreference = 'Stop'
$output = [IO.Path]::GetFullPath($OutputDirectory)
$runtime = Join-Path $output 'runtime'
$packages = Join-Path $output 'packages'
& (Join-Path $PSScriptRoot 'export-electron-runtime.ps1') -OutputDirectory $runtime -SdkVersion $SdkVersion -AllowDirty:$AllowDirty -SignFile $SignFile -RequireSignature:$RequireSignature
Push-Location $AdapterDirectory
try {
    $arguments = @('run', 'pack:windows', '--', '--runtime', $runtime, '--version', $NpmVersion, '--output', $packages)
    if ($AllowDirty) { $arguments += '--allow-dirty' }
    & npm @arguments
    if ($LASTEXITCODE -ne 0) { throw 'npm pack failed.' }
    & npm run verify:windows:tarballs -- $packages
    if ($LASTEXITCODE -ne 0) { throw 'npm tarball acceptance failed.' }
} finally { Pop-Location }
Write-Output "Verified npm artifacts: $packages"
