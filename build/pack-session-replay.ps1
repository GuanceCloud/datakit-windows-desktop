[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [string]$OutputDirectory = 'dist/session-replay',
    [Parameter(Mandatory = $true)]
    [string]$PackageVersion
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$repositoryRoot = Split-Path -Parent $PSScriptRoot
$project = Join-Path $repositoryRoot 'src/Guance.Windows.SessionReplay/Guance.Windows.SessionReplay.csproj'
if ($PackageVersion -cnotmatch '^(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)(?:-(?:alpha|beta)\.[1-9][0-9]*)?$') {
    throw 'Unsupported package version.'
}
$outputPath = if ([IO.Path]::IsPathRooted($OutputDirectory)) {
    [IO.Path]::GetFullPath($OutputDirectory)
} else {
    [IO.Path]::GetFullPath((Join-Path $repositoryRoot $OutputDirectory))
}
& dotnet pack $project -c $Configuration -m:1 --no-restore --output $outputPath "-p:PackageVersion=$PackageVersion"
if ($LASTEXITCODE -ne 0) { throw 'Session Replay packaging failed.' }

Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::OpenRead((Join-Path $outputPath "Guance.Windows.SessionReplay.$PackageVersion.nupkg"))
try {
    $entry = $archive.GetEntry('Guance.Windows.SessionReplay.nuspec')
    $reader = [IO.StreamReader]::new($entry.Open())
    try { [xml]$manifest = $reader.ReadToEnd() } finally { $reader.Dispose() }
    $dependencies = @($manifest.SelectNodes("//*[local-name()='dependency' and @id='Guance.Windows']"))
    if ($dependencies.Count -ne 4) { throw 'Session Replay package must declare all core SDK target framework dependencies.' }
    foreach ($dependency in $dependencies) {
        if ($dependency.version -cne "[$PackageVersion]") {
            throw 'Session Replay package and core SDK must use matching versions.'
        }
    }
} finally { $archive.Dispose() }
Write-Output "Local Session Replay package validated: Guance.Windows.SessionReplay $PackageVersion"
