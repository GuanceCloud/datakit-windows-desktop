"use strict";

const { contextBridge } = require("electron");
const { installElectronRumPreload } = require("@cloudcare/electron-native-adapter/preload/install");

installElectronRumPreload();
contextBridge.exposeInMainWorld(
  "guanceMixedModeSample",
  Object.freeze({ bundled: true }),
);
