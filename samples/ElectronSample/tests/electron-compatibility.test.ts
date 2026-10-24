import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

import { describe, expect, it } from "vitest";

import viteConfig from "../vite.config";

const sampleRoot = path.resolve(
  path.dirname(fileURLToPath(import.meta.url)),
  "..",
);
const packageMetadata = JSON.parse(
  fs.readFileSync(path.join(sampleRoot, "package.json"), "utf8"),
) as {
  scripts: Record<string, string>;
  dependencies: Record<string, string>;
  devDependencies: Record<string, string>;
  engines: Record<string, string>;
};

describe("Electron compatibility baseline", () => {
  it("preserves the Electron 22 baseline for Windows 7 SP1 through Windows 11", () => {
    expect(packageMetadata.devDependencies.electron).toBe("22.3.27");
    expect(packageMetadata.dependencies["@cloudcare/electron-native-adapter"]).toBe(
      "file:../../artifacts/npm/electron-native-adapter.tgz",
    );
    expect(packageMetadata.devDependencies["@electron/packager"]).toBe(
      "20.0.4",
    );
    expect(packageMetadata.engines.node).toBe(">=22.12");
    expect(packageMetadata.scripts["electron:install"]).toBe(
      "node node_modules/electron/install.js",
    );
  });

  it("keeps the conservative Chromium renderer target", () => {
    expect(viteConfig.build?.target).toBe("chrome108");
  });
});
