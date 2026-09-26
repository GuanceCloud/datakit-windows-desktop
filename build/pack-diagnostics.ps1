[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [string]$OutputDirectory = 'dist/diagnostics',
    [Parameter(Mandatory = $true)]
    [string]$PackageVersion,
    [switch]$SkipTests
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$repositoryRoot = Split-Path -Parent $PSScriptRoot
$project = Join-Path $repositoryRoot 'src/Guance.Windows.Diagnostics/Guance.Windows.Diagnostics.csproj'
$tests = Join-Path $repositoryRoot 'tests/Guance.Windows.Diagnostics.Tests/Guance.Windows.Diagnostics.Tests.csproj'
if ($PackageVersion -cnotmatch '^(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)(?:-(?:alpha|beta)\.[1-9][0-9]*)?$') {
    throw 'Unsupported package version.'
}
$outputPath = if ([IO.Path]::IsPathRooted($OutputDirectory)) {
    [IO.Path]::GetFullPath($OutputDirectory)
} else {
    [IO.Path]::GetFullPath((Join-Path $repositoryRoot $OutputDirectory))
}
if (-not $SkipTests) {
    & dotnet test $tests -c $Configuration -m:1
    if ($LASTEXITCODE -ne 0) { throw 'Diagnostics tests failed.' }
}
# This opt-in script creates local packages only. Release tagging/publishing remains
# a separate, explicitly authorized operation in the existing NuGet release stream.
& dotnet pack $project -c $Configuration -m:1 --output $outputPath "-p:PackageVersion=$PackageVersion"
if ($LASTEXITCODE -ne 0) { throw 'Diagnostics packaging failed.' }

Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::OpenRead((Join-Path $outputPath "Guance.Windows.Diagnostics.$PackageVersion.nupkg"))
try {
    $entry = $archive.GetEntry('Guance.Windows.Diagnostics.nuspec')
    $reader = [IO.StreamReader]::new($entry.Open())
    try { [xml]$manifest = $reader.ReadToEnd() } finally { $reader.Dispose() }
    $dependencies = @($manifest.SelectNodes("//*[local-name()='dependency' and @id='Guance.Windows']"))
    if ($dependencies.Count -eq 0) { throw 'Diagnostics package must declare its core SDK dependency.' }
    foreach ($dependency in $dependencies) {
        if ($dependency.version -cne "[$PackageVersion]") {
            throw 'Diagnostics package and its internal bridge dependency must use matching versions.'
        }
    }
} finally { $archive.Dispose() }
Write-Output "Local diagnostics package validated: Guance.Windows.Diagnostics $PackageVersion"
