"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const test = require("node:test");

const sampleRoot = path.resolve(__dirname, "..");

test("Mixed Mode consumes the local npm adapter and owns one SDK Handle", () => {
  const adapterEntry = require.resolve("@cloudcare/electron-native-adapter");
  const adapter = require(adapterEntry);
  assert.equal(typeof adapter.connectMixedMode, "function");
  assert.doesNotMatch(adapterEntry, /vcpkg_installed/i);
  const manifest = JSON.parse(fs.readFileSync(path.join(sampleRoot, "vcpkg.json"), "utf8"));
  const configuration = JSON.parse(
    fs.readFileSync(path.join(sampleRoot, "vcpkg-configuration.json"), "utf8"),
  );
  const nativeDependency = manifest.dependencies.find(
    (dependency) => dependency.name === "guance-windows-native",
  );
  const mainProcess = fs.readFileSync(path.join(sampleRoot, "main.cjs"), "utf8");

  assert.equal(manifest["version-string"], "0");
  assert.equal(nativeDependency["version>="], undefined);
  assert.equal(configuration.registries, undefined);
  assert.equal(nativeDependency.features, undefined);
  const packageManifest = JSON.parse(
    fs.readFileSync(path.join(sampleRoot, "package.json"), "utf8"),
  );
  assert.equal(
    packageManifest.dependencies["@cloudcare/electron-native-adapter"],
    "file:../../../../ft-sdk-electron-native-adapter",
  );
  assert.equal(fs.existsSync(path.join(sampleRoot, "native-owned-bridge.cjs")), false);
  assert.equal(fs.existsSync(path.join(sampleRoot, "rum-line-protocol.cjs")), false);
  assert.equal(fs.existsSync(path.join(sampleRoot, "native-host", "main.cpp")), true);
  assert.doesNotMatch(mainProcess, /guance_windows_electron_bridge/);
  assert.match(mainProcess, /require\(["']@cloudcare\/electron-native-adapter["']\)/);
  assert.doesNotMatch(mainProcess, /tools["',\s\)]*[\s\S]*guance-windows-native["',\s\)]*[\s\S]*electron/);
  const preloadSource = fs.readFileSync(path.join(sampleRoot, "preload-source.cjs"), "utf8");
  assert.match(preloadSource, /@cloudcare\/electron-native-adapter\/preload\/install/);
  const nativeHost = fs.readFileSync(path.join(sampleRoot, "native-host", "main.cpp"), "utf8");
  assert.match(nativeHost, /guance_electron_bridge_server_start\(sdk, &options\)/);
  assert.match(nativeHost, /guance_electron_bridge_server_stop\(bridge\)[\s\S]*guance_sdk_shutdown\(sdk\)/);
  const installScript = fs.readFileSync(
    path.join(sampleRoot, "scripts", "install-native.ps1"),
    "utf8",
  );
  assert.match(installScript, /prepare-vcpkg-local-overlay-port\.ps1/);
  assert.doesNotMatch(installScript, /ReleaseTag|0\.1\.0-alpha/);
  assert.equal(
    fs.existsSync(
      path.join(sampleRoot, "vcpkg_installed", "x64-windows", "tools", "guance-windows-native", "electron"),
    ),
    false,
  );
});
