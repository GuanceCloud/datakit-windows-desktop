[CmdletBinding()]
param(
    [ValidateSet('Loopback', 'Canary', 'Dataway')][string]$Mode = 'Loopback',
    [ValidateSet('All', 'Managed', 'Native')][string]$Target = 'All',
    [string]$SampleConfigPath = 'samples/rum.local.json',
    [string]$CanaryEvidencePath,
    [switch]$SkipBuild
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = Split-Path -Parent $PSScriptRoot
$runId = 'self-traffic-' + $Mode.ToLowerInvariant() + '-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + [Guid]::NewGuid().ToString('N').Substring(0, 6)
$output = Join-Path $root "artifacts/performance/$runId"
[IO.Directory]::CreateDirectory($output) | Out-Null
$profile = Join-Path $root 'tests/PerformanceHarness/load-profile.self-traffic.json'
$nativeSdk = Join-Path $root '.build/self-traffic-native/Release/guance_windows_native.dll'
$nativeDiagnostics = Join-Path (Split-Path $nativeSdk) 'guance_windows_diagnostics.dll'
$nativeBuild = Join-Path $root '.build/self-traffic-validation-host'
$managedRoot = Join-Path $root 'tests/PerformanceHarness/ManagedWpfHost'
$fakeRoot = Join-Path $root 'tests/PerformanceHarness/FakeIntake'
$secret = 'local-validation-' + [Guid]::NewGuid().ToString('N')
$config = $null
if ($Mode -eq 'Dataway') {
    $path = if ([IO.Path]::IsPathRooted($SampleConfigPath)) { $SampleConfigPath } else { Join-Path $root $SampleConfigPath }
    $config = Get-Content -Raw -LiteralPath $path | ConvertFrom-Json
    foreach ($key in @('DatawayUrl', 'ClientToken', 'RumAppId', 'ServiceName', 'Env', 'Version')) {
        if ([string]::IsNullOrWhiteSpace($config.$key)) { throw "Missing configuration field: $key" }
    }
    $endpoint = [Uri]$config.DatawayUrl
    if ($endpoint.Scheme -notin @('http', 'https') -or $endpoint.Query -or $endpoint.UserInfo) { throw 'Invalid Dataway URL.' }
    $secret = [string]$config.ClientToken
}

function Start-Owned([string]$exe, [string[]]$arguments, [hashtable]$environment = @{}) {
    $info = [Diagnostics.ProcessStartInfo]::new()
    $info.FileName = $exe
    $info.WorkingDirectory = $root
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    # PowerShell hosts can expose both Path and PATH; MSBuild rejects duplicates.
    $inherited = @{}
    foreach ($entry in $info.Environment.GetEnumerator()) { $inherited[$entry.Key] = $entry.Value }
    $info.Environment.Clear()
    foreach ($entry in $inherited.GetEnumerator()) { $info.Environment[$entry.Key] = $entry.Value }
    $info.Environment['MSBUILDDISABLENODEREUSE'] = '1'
    $info.Environment['DOTNET_CLI_TELEMETRY_OPTOUT'] = '1'
    foreach ($arg in $arguments) { $info.ArgumentList.Add($arg) }
    foreach ($entry in $environment.GetEnumerator()) { $info.Environment[$entry.Key] = [string]$entry.Value }
    $process = [Diagnostics.Process]::Start($info)
    return @{ Process=$process; Stdout=$process.StandardOutput.ReadToEndAsync(); Stderr=$process.StandardError.ReadToEndAsync() }
}
function Complete-Owned($owned, [string]$name, [int]$seconds = 180) {
    if ($owned.ContainsKey('Completed')) { return }
    $timedOut = -not $owned.Process.WaitForExit($seconds * 1000)
    if ($timedOut) { $owned.Process.Kill($true); $owned.Process.WaitForExit() }
    $raw = $owned.Stdout.GetAwaiter().GetResult() + $owned.Stderr.GetAwaiter().GetResult()
    $leaked = $raw.Contains($secret, [StringComparison]::Ordinal)
    $safe = $raw.Replace($secret, '[REDACTED]')
    [IO.File]::WriteAllText((Join-Path $output "$name.log"), $safe)
    $code = $owned.Process.ExitCode
    $owned.Process.Dispose()
    $owned.Completed = $true
    if ($timedOut) { throw "$name exceeded its bounded timeout; only its owned process tree was stopped." }
    if ($leaked) { throw "$name exposed a token; captured output was redacted." }
    if ($code -ne 0) { throw "$name exited with code $code. See its local log." }
}
function Build-Step([string]$name, [string]$exe, [string[]]$arguments) {
    Write-Output "Building $name (sequential)."
    Complete-Owned (Start-Owned $exe $arguments) $name
}
function Read-Counter($summary, [string]$key) {
    $property = $summary.counters.PSObject.Properties[$key]
    if ($null -eq $property) { return $null }
    return $property.Value
}
function Read-ReceiverCounter($snapshot, [string]$channel, [string]$field) {
    $flow = $snapshot.flows.PSObject.Properties[$channel]
    if ($null -eq $flow) { return 0L }
    return [long]$flow.Value.$field
}
function Assert-NoToken([string]$directory) {
    foreach ($file in Get-ChildItem -LiteralPath $directory -File -Recurse | Where-Object { $_.Extension -in @('.json', '.jsonl', '.log', '.txt', '.csv') }) {
        $text = [IO.File]::ReadAllText($file.FullName)
        if ($text.Contains($secret, [StringComparison]::Ordinal)) {
            [IO.File]::WriteAllText($file.FullName, $text.Replace($secret, '[REDACTED]'))
            throw 'A generated artifact exposed a token; its content was redacted.'
        }
    }
}
function Invoke-CanaryMatrix {
    $implementations = if ($Target -eq 'All') { @('Managed', 'Native') } else { @($Target) }
    foreach ($implementation in $implementations) {
        foreach ($fault in @('success', 'timeout', 'dns', 'tls', 'client-4xx', 'server-5xx')) {
            $script:secret = 'canary-' + [Guid]::NewGuid().ToString('N')
            $name = $implementation.ToLowerInvariant() + '-' + $fault
            $caseOutput = Join-Path $output $name
            $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
            $listener.Start(); $port = $listener.LocalEndpoint.Port; $listener.Stop()
            $uri = "http://127.0.0.1:$port"
            $intake = switch ($fault) { 'dns' { 'http://self-traffic-' + [Guid]::NewGuid().ToString('N') + '.invalid' }; 'tls' { "https://127.0.0.1:$port" }; default { $uri } }
            $status = switch ($fault) { 'client-4xx' { '401' }; 'server-5xx' { '503' }; default { '200' } }
            $delay = if ($fault -eq 'timeout') { '6000' } else { '0' }
            $helper = $null
            try {
                $helper = Start-Owned (Join-Path $fakeRoot 'bin/Release/net8.0/Guance.Windows.Performance.FakeIntake.exe') @('--port', "$port", '--output', (Join-Path $caseOutput 'intake'), '--status', $status, '--delay-ms', $delay)
                $ready = $false
                for ($i=0; $i -lt 40; $i++) {
                    try { $ready = (Invoke-RestMethod "$uri/__health" -TimeoutSec 1).ready; if ($ready) { break } } catch {}
                    Start-Sleep -Milliseconds 200
                }
                if (-not $ready) { throw 'Canary intake not ready.' }
                $arguments = @('--run-id', "$runId-$name", '--output', $caseOutput, '--profile', (Join-Path $root 'tests/PerformanceHarness/load-profile.token-fault.json'), '--intake-url', $intake, '--duration-scale', '1', '--headless', '--skip-intake-control', '--skip-final-flush', '--http-timeout-ms', '1000')
                if ($implementation -eq 'Managed') {
                    $exe = Join-Path $managedRoot 'bin/Release/net8.0-windows10.0.17763.0/candidate/net8.0-windows10.0.17763.0/Guance.Windows.Performance.ManagedWpfHost.exe'
                    $arguments += @('--workload-url', $uri, '--skip-webview')
                } else {
                    $exe = Join-Path $nativeBuild 'Release/guance_windows_performance_native_host.exe'
                    $arguments += @('--mode', 'candidate', '--sdk-dll', $nativeSdk)
                }
                Write-Output "Canary $implementation/$fault (no real credential)."
                Complete-Owned (Start-Owned $exe $arguments @{GUANCE_PERF_CLIENT_TOKEN=$secret; GUANCE_PERF_SELF_TRAFFIC='1'; GUANCE_PERF_WORKERS='1'}) $name 90
                Invoke-RestMethod -Uri "$uri/__shutdown" -Method Post -TimeoutSec 2 | Out-Null
                Complete-Owned $helper "$name-intake" 10
                $helper = $null
                Assert-NoToken $caseOutput
                $hostSummary = Get-Content -Raw -LiteralPath (Join-Path $caseOutput 'summary.json') | ConvertFrom-Json
                if ($hostSummary.tokenLeakCount -ne 0) { throw 'Host token guard detected a leak.' }
                $ends = @(Get-Content -LiteralPath (Join-Path $caseOutput 'self-traffic-export/events.jsonl') | ForEach-Object { $_ | ConvertFrom-Json } | Where-Object { $_.event_type -eq 'upload_end' })
                $matches = @($ends | Where-Object {
                    $attempt = $_
                    switch ($fault) {
                        'success' { $attempt.outcome -eq 'success' }
                        'client-4xx' { $attempt.http_status -eq 401 }
                        'server-5xx' { $attempt.http_status -eq 503 }
                        default { $attempt.outcome -in @('timeout', 'transport_error', 'transport_failure') }
                    }
                })
                if ($matches.Count -lt 1) { throw "Canary $name did not observe its expected transport outcome." }
                $metadata.results += [ordered]@{implementation=$implementation; fault=$fault; expected_outcome_observed=$true; token_leak_count=0; observed_attempts=$ends.Count}
                $metadata | ConvertTo-Json -Depth 15 | Set-Content -LiteralPath $metadataPath -Encoding utf8
            } finally {
                if ($null -ne $helper) {
                    try { Invoke-RestMethod -Uri "$uri/__shutdown" -Method Post -TimeoutSec 2 | Out-Null } catch {}
                    Complete-Owned $helper "$name-intake" 10
                }
            }
        }
    }
}

$gitHead = (& git -C $root rev-parse HEAD | Out-String).Trim()
$usedProfile = if ($Mode -eq 'Canary') { Join-Path $root 'tests/PerformanceHarness/load-profile.token-fault.json' } else { $profile }
Copy-Item -LiteralPath $usedProfile -Destination (Join-Path $output 'workload-profile.json')
$metadata = [ordered]@{
    schema_version=1; run_id=$runId; started_at=[DateTimeOffset]::UtcNow.ToString('O'); mode=$Mode
    sdk_commit=$gitHead; target=$Target; workload='real SDK APIs, test-generated events, native/WPF replay capture'
    claim='functional traffic validation; not production load or performance acceptance'
    profile_sha256=(Get-FileHash $usedProfile).Hash
    build_jobs=2; managed_build_jobs=1; host_workers=1; hosts_concurrent=1
    results=@(); state='running'
}
$metadataPath = Join-Path $output 'validation.json'
if ($Mode -eq 'Dataway') {
    if ([string]::IsNullOrWhiteSpace($CanaryEvidencePath)) { throw 'Run -Mode Canary first and supply its validation.json via -CanaryEvidencePath.' }
    $canaryEvidence = Get-Content -Raw -LiteralPath $CanaryEvidencePath | ConvertFrom-Json
    if ($canaryEvidence.mode -ne 'Canary' -or $canaryEvidence.state -ne 'passed' -or $canaryEvidence.sdk_commit -ne $gitHead -or ($canaryEvidence.target -ne 'All' -and $canaryEvidence.target -ne $Target)) { throw 'Canary evidence does not cover this SDK revision/target.' }
    $metadata.canary_evidence = [IO.Path]::GetFullPath($CanaryEvidencePath)
}
$metadata | ConvertTo-Json -Depth 15 | Set-Content -LiteralPath $metadataPath -Encoding utf8
Write-Output "Run: $runId"
$fake = $null
$base = $null
try {
    if (-not $SkipBuild) {
        $dotnet = (Get-Command dotnet).Source
        Build-Step 'build-fake' $dotnet @('build', "$fakeRoot/Guance.Windows.Performance.FakeIntake.csproj", '-c', 'Release', '-m:1', '-nr:false', '-p:NuGetAudit=false', '--nologo')
        if ($Target -in @('All', 'Managed')) {
            Build-Step 'build-managed' $dotnet @('build', "$managedRoot/Guance.Windows.Performance.ManagedWpfHost.csproj", '-c', 'Release', '-p:GuanceSdkMode=candidate', '-m:1', '-nr:false', '-p:NuGetAudit=false', '--nologo')
        }
        if ($Target -in @('All', 'Native')) {
            . (Join-Path $PSScriptRoot 'common-tools.ps1')
            $cmake = Resolve-CMakeExecutable
            Build-Step 'configure-native-host' $cmake @('-S', (Join-Path $root 'tests/PerformanceHarness/NativeHost'), '-B', $nativeBuild, '-G', 'Visual Studio 17 2022', '-A', 'x64')
            Build-Step 'build-native-host' $cmake @('--build', $nativeBuild, '--config', 'Release', '--parallel', '2')
        }
    }
    if ($Mode -eq 'Canary') {
        Invoke-CanaryMatrix
        $metadata.state = 'passed'
        return
    }
    $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
    $listener.Start(); $port = $listener.LocalEndpoint.Port; $listener.Stop()
    $base = "http://127.0.0.1:$port"
    $fakeExe = Join-Path $fakeRoot 'bin/Release/net8.0/Guance.Windows.Performance.FakeIntake.exe'
    $fake = Start-Owned $fakeExe @('--port', "$port", '--output', (Join-Path $output 'loopback'), '--status', '200')
    $ready = $false
    for ($i=0; $i -lt 40; $i++) {
        try { $ready = (Invoke-RestMethod "$base/__health" -TimeoutSec 1).ready; if ($ready) { break } } catch {}
        Start-Sleep -Milliseconds 200
    }
    if (-not $ready) { throw 'Owned local helper did not become ready.' }
    if ($Mode -eq 'Loopback') { $endpoint = [Uri]$base }
    $targets = if ($Target -eq 'All') { @('Managed', 'Native') } else { @($Target) }
    foreach ($implementation in $targets) {
        $caseId = $runId + '-' + $implementation.ToLowerInvariant()
        $caseOutput = Join-Path $output $implementation.ToLowerInvariant()
        [IO.Directory]::CreateDirectory($caseOutput) | Out-Null
        $environment = @{
            GUANCE_PERF_CLIENT_TOKEN=$secret; GUANCE_PERF_SELF_TRAFFIC='1'; GUANCE_PERF_WORKERS='1'
            GUANCE_PERF_RUM_APP_ID='windows-self-traffic-validation'; GUANCE_PERF_SERVICE_NAME='windows-self-traffic-validation'
            GUANCE_PERF_ENV='local'; GUANCE_PERF_VERSION='self-traffic-validation'
        }
        if ($Mode -eq 'Dataway') {
            $environment.GUANCE_PERF_RUM_APP_ID=$config.RumAppId
            $environment.GUANCE_PERF_SERVICE_NAME=$config.ServiceName
            $environment.GUANCE_PERF_ENV=$config.Env
            $environment.GUANCE_PERF_VERSION=$config.Version
        }
        $arguments = @('--run-id', $caseId, '--output', $caseOutput, '--profile', $profile,
            '--intake-url', $endpoint.AbsoluteUri.TrimEnd('/'), '--duration-scale', '1', '--headless',
            '--skip-intake-control', '--http-timeout-ms', '10000', '--flush-timeout-seconds', '60')
        if ($implementation -eq 'Managed') {
            $exe = Join-Path $managedRoot 'bin/Release/net8.0-windows10.0.17763.0/candidate/net8.0-windows10.0.17763.0/Guance.Windows.Performance.ManagedWpfHost.exe'
            $arguments += @('--workload-url', $base, '--skip-webview')
        } else {
            if (-not (Test-Path $nativeDiagnostics)) { throw 'Build optional native diagnostics before validation.' }
            $exe = Join-Path $nativeBuild 'Release/guance_windows_performance_native_host.exe'
            $arguments += @('--mode', 'candidate', '--sdk-dll', $nativeSdk)
        }
        Write-Output "Running $implementation with real SDK producers and public diagnostics."
        $serverBefore = Invoke-RestMethod "$base/__stats" -TimeoutSec 2
        Complete-Owned (Start-Owned $exe $arguments $environment) $implementation.ToLowerInvariant() 120
        $serverAfter = Invoke-RestMethod "$base/__stats" -TimeoutSec 2
        Assert-NoToken $caseOutput
        $summaryPath = Join-Path $caseOutput 'self-traffic-export/summary.json'
        $summary = Get-Content -Raw -LiteralPath $summaryPath | ConvertFrom-Json
        $records = @(Get-Content -LiteralPath (Join-Path $caseOutput 'self-traffic-export/events.jsonl') | ForEach-Object { $_ | ConvertFrom-Json })
        $channelResults = @()
        foreach ($channel in @('rum', 'log', 'replay')) {
            $key = "$channel.upload_end"
            $ends = @($records | Where-Object { $_.event_type -eq 'upload_end' -and $_.channel -eq $channel })
            $successes = @($ends | Where-Object { $_.outcome -eq 'success' -and $_.http_status -ge 200 -and $_.http_status -lt 300 })
            $bytes = if ($implementation -eq 'Managed') { Read-Counter $summary "$key.request_body_bytes" } else { Read-Counter $summary "$key.submitted_body_bytes" }
            $row = [ordered]@{ channel=$channel; attempts=(Read-Counter $summary "$key.observations"); successful_http_attempts=$successes.Count; http_statuses=@($ends | ForEach-Object { $_.http_status } | Sort-Object -Unique); request_body_bytes=(Read-Counter $summary "$key.request_body_bytes"); response_body_bytes=(Read-Counter $summary "$key.response_body_bytes"); submitted_body_bytes=(Read-Counter $summary "$key.submitted_body_bytes"); detail_count=$ends.Count }
            $field = if ($implementation -eq 'Managed') { 'request_body_bytes' } else { 'submitted_body_bytes' }
            $row.detail_body_sum = ($ends | Measure-Object -Property $field -Sum).Sum
            if ($Mode -eq 'Loopback') {
                $row.receiver_body_bytes = (Read-ReceiverCounter $serverAfter $channel 'compressedBytes') - (Read-ReceiverCounter $serverBefore $channel 'compressedBytes')
                $row.receiver_requests = (Read-ReceiverCounter $serverAfter $channel 'requestCount') - (Read-ReceiverCounter $serverBefore $channel 'requestCount')
                $row.receiver_counter_source = 'actual body reads before decompression'
                if ($row.receiver_body_bytes -ne $bytes -or $row.receiver_requests -ne $ends.Count) { throw "$implementation/$channel differs from actual receiver body reads." }
            }
            $channelResults += $row
            if ($ends.Count -lt 1 -or $null -eq $bytes -or $bytes -le 0) { throw "$implementation/$channel has no observed positive body bytes." }
            if ($successes.Count -lt 1) { throw "$implementation/$channel has no successful HTTP upload." }
            if ($row.detail_body_sum -ne $bytes -or $ends.Count -ne $row.attempts) { throw "$implementation/$channel detail/aggregate accounting differs." }
            if ($successes.Count -ne $ends.Count) { throw "$implementation/$channel includes failed uploads; inspect retained evidence." }
        }
        $corePath = if ($implementation -eq 'Managed') { Join-Path (Split-Path $exe) 'Guance.Windows.dll' } else { $nativeSdk }
        $collectorPath = if ($implementation -eq 'Managed') { Join-Path (Split-Path $exe) 'Guance.Windows.Diagnostics.dll' } else { $nativeDiagnostics }
        $metadata.results += [ordered]@{ implementation=$implementation; run_id=$caseId; summary=$summaryPath; state=$summary.state; incomplete=$summary.incomplete; sdk_sha256=(Get-FileHash $corePath).Hash; collector_sha256=(Get-FileHash $collectorPath).Hash; host_sha256=(Get-FileHash $exe).Hash; channels=$channelResults }
        $metadata | ConvertTo-Json -Depth 15 | Set-Content -LiteralPath $metadataPath -Encoding utf8
        if ($summary.incomplete) { throw "$implementation diagnostics is incomplete; retain its partial evidence." }
        Write-Output "${implementation}: all three channels have successful uploads and positive measured/submitted body counts."
    }
    $metadata.state = 'passed'
} catch {
    $metadata.state = 'failed'
    $metadata.failure = $_.Exception.Message.Replace($secret, '[REDACTED]')
    throw
} finally {
    if ($null -ne $fake) {
        try { if (-not $fake.Process.HasExited) { Invoke-RestMethod -Uri "$base/__shutdown" -Method Post -TimeoutSec 3 | Out-Null } } catch {}
        try { Complete-Owned $fake 'loopback-helper' 10 } catch { Write-Warning 'Local helper cleanup required forced termination or returned an error; see log.' }
    }
    $metadata.ended_at = [DateTimeOffset]::UtcNow.ToString('O')
    $metadata | ConvertTo-Json -Depth 15 | Set-Content -LiteralPath $metadataPath -Encoding utf8
    Write-Output "Evidence: $metadataPath"
}
