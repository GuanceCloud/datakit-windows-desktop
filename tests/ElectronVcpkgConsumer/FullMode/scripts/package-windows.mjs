import path from "node:path";
import { fileURLToPath } from "node:url";
import { packager } from "@electron/packager";
import { stageWindowsRuntime } from "@cloudcare/electron-native-adapter/packaging/windows";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const apps = await packager({
  dir: root, out: path.join(root, "release"), name: "ElectronNpmFullMode",
  platform: "win32", arch: "x64", asar: true, overwrite: true, prune: true,
  ignore: [/[/\\](?:release|\.build|tests|scripts)(?:[/\\]|$)/],
});
for (const app of apps) {
  stageWindowsRuntime({ resourcesDirectory: path.join(app, "resources"), arch: "x64" });
  console.log(app);
}
