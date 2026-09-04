"use strict";

const { contextBridge, ipcRenderer } = require("electron");
const {
  installElectronRumPreload,
} = require("@cloudcare/electron-native-adapter/preload/install");

const desktopBridge = Object.freeze({
  getBootstrap: () => ipcRenderer.invoke("app:get-bootstrap"),
  minimize: () => ipcRenderer.send("window:minimize"),
  toggleMaximize: () => ipcRenderer.invoke("window:toggle-maximize"),
  close: () => ipcRenderer.send("window:close"),
  selectWorkspace: () => ipcRenderer.invoke("native:select-workspace"),
  openRemoteWorkspace: () => ipcRenderer.invoke("hybrid:open-remote"),
  showNotification: (message) => ipcRenderer.invoke("native:show-notification", message),
  runNativeAcceptanceScenario: () => ipcRenderer.invoke("native:run-acceptance-scenario"),
  crashNativeBridge: () => ipcRenderer.invoke("native:crash-bridge"),
});

if (!process.argv.includes("--guance-rum-only-preload")) {
  contextBridge.exposeInMainWorld("guanceDesktop", desktopBridge);
}

installElectronRumPreload({ contextBridge, ipcRenderer });
