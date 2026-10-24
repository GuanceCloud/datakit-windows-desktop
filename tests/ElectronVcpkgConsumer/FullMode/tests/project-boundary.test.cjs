"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const test = require("node:test");
const root = path.resolve(__dirname, "..");

test("Full Mode loads copied npm tarballs without a native build toolchain", () => {
  const entry = require.resolve("@cloudcare/electron-native-adapter");
  assert.ok(entry.startsWith(path.join(root, "node_modules")), "adapter must be installed, not a sibling source link");
  assert.equal(typeof require(entry).startFullMode, "function");
  assert.equal(fs.existsSync(path.join(root, "vcpkg.json")), false);
  const metadata = JSON.parse(fs.readFileSync(path.join(root, "package.json"), "utf8"));
  assert.match(metadata.dependencies["@cloudcare/electron-native-adapter"], /\.tgz$/);
  assert.doesNotMatch(fs.readFileSync(path.join(root, "main.cjs"), "utf8"), /vcpkg_installed|nativeDirectory:/);
});
