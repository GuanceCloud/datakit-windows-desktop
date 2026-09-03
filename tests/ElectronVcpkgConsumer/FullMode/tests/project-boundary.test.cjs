"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const test = require("node:test");

const sampleRoot = path.resolve(__dirname, "..");

test("Full Mode consumes the local npm adapter and the vcpkg Bridge EXE feature", () => {
  const adapterEntry = require.resolve("@cloudcare/electron-native-adapter");
  const adapter = require(adapterEntry);
  assert.equal(typeof adapter.startFullMode, "function");
  assert.doesNotMatch(adapterEntry, /vcpkg_installed/i);
  const manifest = JSON.parse(fs.readFileSync(path.join(sampleRoot, "vcpkg.json"), "utf8"));
  const configuration = JSON.parse(
    fs.readFileSync(path.join(sampleRoot, "vcpkg-configuration.json"), "utf8"),
  );
  const nativeDependency = manifest.dependencies.find(
    (dependency) => dependency.name === "guance-windows-native",
  );

  assert.equal(manifest["version-string"], "0");
  assert.equal(nativeDependency["version>="], undefined);
  assert.equal(configuration.registries, undefined);
  assert.deepEqual(nativeDependency.features, ["electron-bridge"]);
  const packageManifest = JSON.parse(
    fs.readFileSync(path.join(sampleRoot, "package.json"), "utf8"),
  );
  assert.equal(
    packageManifest.dependencies["@cloudcare/electron-native-adapter"],
    "file:../../../../ft-sdk-electron-native-adapter",
  );
  assert.equal(fs.existsSync(path.join(sampleRoot, "native-owned-bridge.cjs")), false);
  assert.equal(fs.existsSync(path.join(sampleRoot, "rum-line-protocol.cjs")), false);
  assert.equal(fs.existsSync(path.join(sampleRoot, "preload.cjs")), false);
  assert.equal(fs.existsSync(path.join(sampleRoot, "native-host")), false);
  const mainProcess = fs.readFileSync(path.join(sampleRoot, "main.cjs"), "utf8");
  assert.match(mainProcess, /require\(["']@cloudcare\/electron-native-adapter["']\)/);
  assert.match(mainProcess, /require\.resolve\(["']@cloudcare\/electron-native-adapter\/preload\/standalone["']\)/);
  assert.doesNotMatch(
    mainProcess,
    /ELECTRON_ADAPTER_DIRECTORY|path\.join\(\s*NATIVE_DIRECTORY,\s*["']electron["']\s*\)/,
  );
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
