[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$MainTarball
)
$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path -Parent $PSScriptRoot
$destination = Join-Path $repositoryRoot 'artifacts\npm'
foreach ($file in @($MainTarball)) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf) -or [IO.Path]::GetExtension($file) -ne '.tgz') {
        throw "Expected an actual npm tarball: $file"
    }
}
New-Item -ItemType Directory -Force -Path $destination | Out-Null
Copy-Item -LiteralPath $MainTarball -Destination (Join-Path $destination 'electron-native-adapter.tgz') -Force
Write-Output 'Single adapter tarball staged. Run npm install --ignore-scripts in the FullMode fixture or ElectronSample, then install the Electron runtime explicitly.'
