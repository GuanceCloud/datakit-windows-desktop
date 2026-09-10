"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const os = require("node:os");
const { once } = require("node:events");
const { spawn } = require("node:child_process");

const sampleRoot = path.resolve(__dirname, "..");
const electronPath = process.env.ELECTRON_COMPAT_EXECUTABLE ||
  path.join(sampleRoot, "node_modules", "electron", "dist", "electron.exe");
const packagedApp = process.env.ELECTRON_PACKAGED_EXECUTABLE;

async function main() {
  const executable = packagedApp || electronPath;
  assert.ok(fs.existsSync(executable), `Missing Electron runtime: ${executable}`);
  const profilePath = fs.mkdtempSync(path.join(os.tmpdir(), "electron-full-smoke-"));
  const child = spawn(packagedApp || electronPath, [
    "--disable-gpu",
    `--user-data-dir=${profilePath}`,
    ...(packagedApp ? [] : [sampleRoot]),
    "--guance-smoke",
  ], {
    cwd: packagedApp ? path.dirname(packagedApp) : sampleRoot,
    env: {
      ...process.env,
      GUANCE_RUM_APP_ID: "electron-full-electron-smoke",
      GUANCE_RUM_DATAKIT_URL: "http://127.0.0.1:9",
      GUANCE_RUM_SERVICE: "electron-full-electron-smoke",
      GUANCE_RUM_ENV: "test",
      GUANCE_RUM_SESSION_REPLAY_ENABLED: "1",
      GUANCE_RUM_REPLAY_PRIVACY_LEVEL: "mask-user-input",
    },
    stdio: ["ignore", "pipe", "pipe"],
    windowsHide: true,
  });
  let stdout = "";
  let stderr = "";
  child.stdout.setEncoding("utf8");
  child.stderr.setEncoding("utf8");
  child.stdout.on("data", (chunk) => { stdout += chunk; });
  child.stderr.on("data", (chunk) => { stderr += chunk; });
  const timeout = setTimeout(() => child.kill(), 30000);
  try {
    const [code, signal] = await once(child, "exit");
    assert.equal(signal, null, stderr);
    assert.equal(code, 0, `${stdout}\n${stderr}`);
    assert.match(stdout, /renderer smoke passed path=full-mode/);
    assert.match(stdout, /\breplay=1\treplay_privacy=mask-user-input\b/);
    assert.match(stdout, /\benqueued=[1-9][0-9]*\b/);
    console.log("PASS full Electron path: Renderer -> Preload -> Main -> Bridge EXE.");
  } finally {
    clearTimeout(timeout);
    if (child.exitCode === null) child.kill();
    fs.rmSync(profilePath, { recursive: true, force: true });
  }
}

main().catch((error) => {
  console.error(error);
  process.exitCode = 1;
});
