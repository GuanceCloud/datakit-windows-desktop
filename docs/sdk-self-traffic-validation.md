# SDK self-traffic functional validation

This Windows x64 check uses actual WPF and Win32 SDK producers, including window
Replay capture. The workload is 20 seconds of low-volume test-generated events,
not a production-user dataset or a performance acceptance benchmark. Hosts run
sequentially with one managed producer worker. The local receiver counts actual
body reads before decompression, independently of Content-Length.

Requirements: .NET SDK 8, Visual Studio 2022 C++ tools, Windows SDK and CMake.
From the repository root, prepare the optional native runtime once:

```powershell
. ./build/common-tools.ps1
$cmake = Resolve-CMakeExecutable
& $cmake -S src/Guance.Windows.Native -B .build/self-traffic-native `
  -G 'Visual Studio 17 2022' -A x64 `
  -DGUANCE_WINDOWS_NATIVE_BUILD_DIAGNOSTICS=ON
& $cmake --build .build/self-traffic-native --config Release --parallel 2
```

Then build the validation hosts and compare all three channels against receiver
bytes. The runner limits managed builds to one job and native builds to two:

```powershell
./build/verify-sdk-self-traffic.ps1 -Mode Loopback
./build/verify-sdk-self-traffic.ps1 -Mode Canary -SkipBuild
```

Canary runs success, timeout, DNS, TLS, HTTP 401 and HTTP 503 cases for both SDKs.
It uses synthetic credentials and checks generated output for leaks. The runner
requires a passing Canary result from the same Git revision before Dataway mode.

Dataway mode sends real test telemetry to the destination in
`samples/rum.local.json`, using that file's existing application/service settings.
Run it only when the destination and these test payloads are authorized. The file
is local and must not be committed; credentials are passed through child-process
environment and are not command-line arguments. Example after approval:

```powershell
./build/verify-sdk-self-traffic.ps1 -Mode Dataway -SkipBuild `
  -CanaryEvidencePath artifacts/performance/<passed-canary-run>/validation.json
```

Each host receives a distinct `test_run_id`. The runner writes ignored evidence
under `artifacts/performance/self-traffic-*`, including:

- `validation.json`: channel checks, HTTP statuses and SDK/collector/host hashes.
- `managed/summary.json`, `native/summary.json`: workload and final SDK/cache state.
- Each host's `self-traffic-export/summary.json` and `events.jsonl`: public collector
  aggregate and attempt-level evidence, exported after business SDK shutdown.
- `loopback/requests.csv`: local receiver measurements. These are authoritative
  only for Loopback mode; the helper does not proxy or measure remote Dataway traffic.

Passing checks require positive values for RUM, log and Replay, successful HTTP
responses, agreement between detail and aggregate totals, and a complete stopped
diagnostic export. Loopback mode also requires exact agreement with receiver bytes
and request counts. Generated output is checked for the configured credential.
Temporary hosts/helpers are bounded and stopped before proceeding to another case.

Managed `request_body_bytes` and `response_body_bytes` count application-stream
body copies. Native exposes `submitted_body_bytes`; native transferred/response
body bytes remain unavailable. Successful native uploads do not widen that source.
Neither implementation measures HTTP/TLS/TCP overhead or instantaneous bandwidth.
HTTP success also does not independently verify backend indexing or query visibility.

The optional host collectors are controlled by `GUANCE_PERF_SELF_TRAFFIC=1`.
The WPF Application must exist before SDK automatic instrumentation is enabled;
otherwise window Replay hooks are not attached. `GUANCE_PERF_WORKERS` controls
managed producer concurrency; this runner always sets it to one.
