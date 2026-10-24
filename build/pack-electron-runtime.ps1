[CmdletBinding(DefaultParameterSetName = 'Release')]
param(
    [Parameter(Mandatory = $true)][string]$OutputDirectory,
    [Parameter(Mandatory = $true, ParameterSetName = 'Release')][string]$ReleaseTag,
    [Parameter(Mandatory = $true, ParameterSetName = 'Local')][string]$SdkVersion,
    [ValidateSet('x64', 'x86', 'arm64')][string]$TargetArch = 'x64',
    [switch]$ReplaySupplement,
    [switch]$AllowDirty,
    [scriptblock]$SignFile,
    [switch]$RequireSignature
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$repositoryRoot = Split-Path -Parent $PSScriptRoot
if ($PSCmdlet.ParameterSetName -eq 'Release') {
    $SdkVersion = & (Join-Path $PSScriptRoot 'resolve-release-tag.ps1') -Tag $ReleaseTag -ExpectedKind vcpkg -CheckChangelog
    $tagCommit = & git -c "safe.directory=$repositoryRoot" -C $repositoryRoot rev-parse --verify "refs/tags/$ReleaseTag^{commit}"
    if ($LASTEXITCODE -ne 0) { throw "Release tag is not available locally: $ReleaseTag" }
    $headCommit = & git -c "safe.directory=$repositoryRoot" -C $repositoryRoot rev-parse HEAD
    if ($LASTEXITCODE -ne 0 -or $headCommit -cne $tagCommit) { throw 'Check out the exact SDK release tag before packing.' }
    if ($AllowDirty) { throw 'ReleaseTag cannot be combined with AllowDirty; use SdkVersion for local verification.' }
}
if ($SdkVersion -cnotmatch '^(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)(?:-(?:alpha|beta)\.[1-9][0-9]*)?$') {
    throw "Unsupported SDK version: $SdkVersion"
}
$output = [IO.Path]::GetFullPath($OutputDirectory)
if ((Test-Path -LiteralPath $output) -and @(Get-ChildItem -LiteralPath $output -Force).Count) {
    throw "OutputDirectory must be empty: $output"
}
$tar = (Get-Command tar.exe -ErrorAction Stop).Source
New-Item -ItemType Directory -Path $output -Force | Out-Null
$stage = Join-Path $output ('.runtime-stage-' + [Guid]::NewGuid().ToString('N'))
$runtime = Join-Path $stage 'runtime'
$kind = if ($ReplaySupplement) { 'replay' } else { 'runtime' }
$assetName = "guance-electron-$kind-$SdkVersion-win32-$TargetArch.tar.gz"
$archive = Join-Path $output $assetName
$complete = $false
try {
    # The exporter rebuilds the selected Release architecture, signs first, audits PE/imports, then hashes.
    $exportArguments = @{ OutputDirectory = $runtime; SdkVersion = $SdkVersion; TargetArch = $TargetArch;
        AllowDirty = $AllowDirty; RequireSignature = $RequireSignature; ReplaySupplement = $ReplaySupplement }
    if ($SignFile) { $exportArguments.SignFile = $SignFile }
    & (Join-Path $PSScriptRoot 'export-electron-runtime.ps1') @exportArguments
    & $tar -czf $archive -C $stage runtime
    if ($LASTEXITCODE -ne 0) { throw 'Creating Electron runtime archive failed.' }
    $checksum = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
    [IO.File]::WriteAllText(($archive + '.sha256'), "$checksum  $assetName`n", (New-Object Text.UTF8Encoding $false))
    $complete = $true
} finally {
    # Both paths are created above under the explicitly resolved output directory.
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
    if (-not $complete) {
        foreach ($partial in @($archive, ($archive + '.sha256'))) {
            if (Test-Path -LiteralPath $partial) { Remove-Item -LiteralPath $partial -Force }
        }
    }
}
Write-Output "Created SDK Release assets: $archive and $archive.sha256"
