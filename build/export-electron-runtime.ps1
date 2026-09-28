[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$OutputDirectory,
    [string]$SdkVersion = "0.1.0",
    [ValidateSet('x64', 'x86', 'arm64')][string]$TargetArch = 'x64',
    [switch]$ReplaySupplement,
    [switch]$AllowDirty,
    [scriptblock]$SignFile,
    [switch]$RequireSignature
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest
$repositoryRoot = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "common-tools.ps1")
Repair-ProcessPath
$output = [IO.Path]::GetFullPath($OutputDirectory)
if ((Test-Path -LiteralPath $output) -and @(Get-ChildItem -LiteralPath $output -Force).Count) {
    throw "OutputDirectory must be empty: $output"
}
$revision = & git -c "safe.directory=$repositoryRoot" -C $repositoryRoot rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $revision -cnotmatch '^[a-f0-9]{40}$') { throw "Cannot establish source revision." }
$status = @(& git -c "safe.directory=$repositoryRoot" -C $repositoryRoot status --porcelain --untracked-files=all)
if ($LASTEXITCODE -ne 0) { throw "Cannot establish source status." }
$dirty = $status.Count -gt 0
if ($dirty -and -not $AllowDirty) { throw "Source is dirty. Commit changes for release or pass -AllowDirty for local verification." }

# Always build here: exporting a stale or Debug binary as Release is not allowed.
& (Join-Path $PSScriptRoot "native-windows-cmake.ps1") -TargetArch $TargetArch -Configuration Release -SdkVersion $SdkVersion -SkipTests -BuildReplay:$ReplaySupplement -BuildJobs 1
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$dumpbin = & $vswhere -latest -products '*' -find 'VC\Tools\MSVC\**\bin\Hostx64\x64\dumpbin.exe' | Select-Object -First 1
if (-not $dumpbin) { throw "dumpbin is required to audit runtime dependencies." }
$source = Join-Path $repositoryRoot "src\Guance.Windows.Native\bin\win-$TargetArch"
New-Item -ItemType Directory -Path $output -Force | Out-Null
$files = [ordered]@{}
$names = if ($ReplaySupplement) { @('guance_windows_replay.dll') }
    else { @('guance_windows_electron_bridge.exe', 'guance_windows_native.dll') }
foreach ($name in $names) {
    $target = Join-Path $output $name
    Copy-Item -LiteralPath (Join-Path $source $name) -Destination $target
    if ($SignFile) { & $SignFile $target }
    $signature = Get-AuthenticodeSignature -LiteralPath $target
    if ($RequireSignature -and $signature.Status -ne 'Valid') { throw "A valid signature is required: $name ($($signature.Status))" }
    $bytes = [IO.File]::ReadAllBytes($target)
    $peOffset = [BitConverter]::ToInt32($bytes, 60)
    if ([BitConverter]::ToUInt16($bytes, $peOffset + 4) -ne @{ x64 = 0x8664; x86 = 0x014c; arm64 = 0xaa64 }[$TargetArch]) { throw "Expected $TargetArch PE: $name" }
    $importsOutput = @(& $dumpbin /nologo /dependents $target)
    if ($LASTEXITCODE -ne 0) { throw "Cannot inspect imports: $name" }
    $imports = @($importsOutput | ForEach-Object { if ($_ -match '^\s+([A-Za-z0-9_.-]+\.dll)\s*$') { $Matches[1] } } | Sort-Object -Unique)
    if (-not $imports.Count -or ($imports | Where-Object { $_ -match '(?i)(vcruntime\d+d|msvcp\d+d|ucrtbased)\.dll$' })) {
        throw "Missing import audit or Debug CRT dependency: $name"
    }
    $files[$name] = [ordered]@{
        size = $bytes.Length
        sha256 = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash.ToLowerInvariant()
        imports = $imports
        signatureStatus = [string]$signature.Status
    }
}
$manifest = [ordered]@{
    schemaVersion = 1
    platform = 'win32'
    arch = $TargetArch
    configuration = 'Release'
    sdkVersion = $SdkVersion
    source = [ordered]@{
        repository = 'rum-desktop-windows-sdk'
        commit = $revision
        dirty = $dirty
        changes = $status
    }
    crt = [ordered]@{
        policy = 'prerequisite'
        prerequisite = "Microsoft Visual C++ v14 $TargetArch Redistributable and Windows Universal CRT"
        appLocalRedistribution = $false
    }
    files = $files
}
if ($ReplaySupplement) {
    $manifest['component'] = 'session-replay'
    $manifest['moduleAbiVersion'] = 1
} else {
    $manifest['protocolVersion'] = 1
}
$manifestName = if ($ReplaySupplement) { 'replay-manifest.json' } else { 'runtime-manifest.json' }
[IO.File]::WriteAllText((Join-Path $output $manifestName), ($manifest | ConvertTo-Json -Depth 10), (New-Object Text.UTF8Encoding $false))
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'LICENSE') -Destination (Join-Path $output 'LICENSE')
Write-Output "Exported Release win32-$TargetArch Electron $(if ($ReplaySupplement) { 'Replay supplement' } else { 'runtime' }) to $output (source dirty: $dirty)."
