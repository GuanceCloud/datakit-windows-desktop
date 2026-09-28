[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [Parameter(Mandatory = $true)]
    [string]$PackageDirectory,
    [Parameter(Mandatory = $true)]
    [string]$PackageVersion
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$repositoryRoot = Split-Path -Parent $PSScriptRoot
$packagePath = [IO.Path]::GetFullPath($PackageDirectory)
$consumerRoot = Join-Path $repositoryRoot ".build/session-replay-consumer/$([Guid]::NewGuid().ToString('N'))"
New-Item -ItemType Directory -Force -Path $consumerRoot | Out-Null

foreach ($withReplay in @($false, $true)) {
    $name = if ($withReplay) { 'WithReplay' } else { 'CoreOnly' }
    $projectRoot = Join-Path $consumerRoot $name
    New-Item -ItemType Directory -Force -Path $projectRoot | Out-Null
    $replayReference = if ($withReplay) {
        "<PackageReference Include=`"Guance.Windows.SessionReplay`" Version=`"$PackageVersion`" />"
    } else { '' }
    $project = @"
<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <OutputType>Exe</OutputType>
    <TargetFramework>net8.0</TargetFramework>
    <ImplicitUsings>enable</ImplicitUsings>
    <Nullable>enable</Nullable>
  </PropertyGroup>
  <ItemGroup>
    <PackageReference Include="Guance.Windows" Version="$PackageVersion" />
    $replayReference
  </ItemGroup>
</Project>
"@
    $program = @'
using Guance.Windows;

var diagnostics = new List<RumDiagnosticEvent>();
var config = new GuanceConfig
{
    DatakitUrl = "http://127.0.0.1:1",
    RumAppId = "replay-package-smoke",
    CacheDirectory = Path.Combine(AppContext.BaseDirectory, "cache"),
    SessionReplay = new RumSessionReplayConfig { Enabled = true },
    DiagnosticListener = diagnostics.Add
};
await using var client = new GuanceClient(config);
client.StartSessionReplayRecording();
var expected = bool.Parse(Environment.GetEnvironmentVariable("EXPECT_REPLAY") ?? "false");
if (client.IsSessionReplayAvailable != expected)
    throw new InvalidOperationException("Session Replay availability does not match the installed packages.");
var missingDiagnostics = diagnostics.Count(item => item.Source == "session_replay_component");
if (missingDiagnostics != (expected ? 0 : 1))
    throw new InvalidOperationException("Missing component diagnostic count is incorrect.");
await client.FlushAsync();
Console.WriteLine("Session Replay package consumer passed: " + expected);
'@
    [IO.File]::WriteAllText((Join-Path $projectRoot 'Consumer.csproj'), $project, [Text.UTF8Encoding]::new($false))
    [IO.File]::WriteAllText((Join-Path $projectRoot 'Program.cs'), $program, [Text.UTF8Encoding]::new($false))
    $projectFile = Join-Path $projectRoot 'Consumer.csproj'
    & dotnet restore $projectFile -m:1 --source $packagePath --packages (Join-Path $consumerRoot 'packages') --ignore-failed-sources -p:NuGetAudit=false
    if ($LASTEXITCODE -ne 0) { throw "$name restore failed." }
    & dotnet build $projectFile -c $Configuration --no-restore -m:1
    if ($LASTEXITCODE -ne 0) { throw "$name build failed." }
    $env:EXPECT_REPLAY = if ($withReplay) { 'true' } else { 'false' }
    try {
        & dotnet run --project $projectFile -c $Configuration --no-build --no-restore
        if ($LASTEXITCODE -ne 0) { throw "$name execution failed." }
    } finally {
        Remove-Item Env:EXPECT_REPLAY -ErrorAction SilentlyContinue
    }
}
