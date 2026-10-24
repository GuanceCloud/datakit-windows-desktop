import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

import { describe, expect, it } from "vitest";

const sampleRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const mainSource = fs.readFileSync(
  path.join(sampleRoot, "src", "main", "main.cjs"),
  "utf8",
);
const preloadSource = fs.readFileSync(
  path.join(sampleRoot, "src", "main", "preload.cjs"),
  "utf8",
);

describe("Electron Native Adapter integration", () => {
  it("uses the public npm Main Process and preload APIs", () => {
    expect(mainSource).toMatch(
      /require\("@cloudcare\/electron-native-adapter"\)/,
    );
    expect(mainSource).toMatch(/await bootstrap\(/);
    expect(preloadSource).toMatch(
      /require\("@cloudcare\/electron-native-adapter\/preload\/install"\)/,
    );
    expect(preloadSource).toMatch(/installElectronRumPreload\(/);
    expect(mainSource).toMatch(/"dist-main", "preload\.cjs"/);
  });

  it("passes percentage sampling settings with fractional compatibility aliases", () => {
    expect(mainSource).toMatch(/sessionSamplingRate:\s*configuration\.rum\.enabled/);
    expect(mainSource).toMatch(/sampleRate:\s*configuration\.rum\.enabled/);
    expect(mainSource).toMatch(/logSamplingRate:\s*configuration\.log\.samplingRate/);
    expect(mainSource).toMatch(/loggingSampleRate:\s*configuration\.log\.sampleRate/);
    expect(mainSource).toMatch(/sessionReplaySamplingRate:\s*configuration\.rum\.sessionReplay\.samplingRate/);
    expect(mainSource).toMatch(/replaySampleRate:\s*configuration\.rum\.sessionReplay\.sampleRate/);
    expect(mainSource).toMatch(/traceSamplingRate:\s*configuration\.trace\.samplingRate/);
    expect(mainSource).toMatch(/traceSampleRate:\s*configuration\.trace\.sampleRate \/ 100/);
  });

  it("does not retain the former sample-owned adapter implementation", () => {
    for (const file of [
      "browser-rum-line-protocol.cjs",
      "electron-application-launch.cjs",
      "electron-monitoring.cjs",
      "electron-process-monitor.cjs",
      "native-owned-rum-bridge.cjs",
      "native-rum-host.cjs",
    ]) {
      expect(fs.existsSync(path.join(sampleRoot, "src", "main", file))).toBe(false);
    }
  });
});
