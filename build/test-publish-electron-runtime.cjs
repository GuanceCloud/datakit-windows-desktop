"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { createHash } = require("node:crypto");
const { publishElectronRuntime } = require("./publish-electron-runtime.cjs");
const hash = (bytes) => createHash("sha256").update(bytes).digest("hex");

function fixture(t, tag = "vcpkg_0.1.0-alpha.7") {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "electron-release-test-"));
  t.after(() => fs.rmSync(directory, { recursive: true, force: true }));
  const version = tag.slice(tag.indexOf("_") + 1);
  const name = `guance-electron-runtime-${version}-win32-x64.tar.gz`;
  const bytes = Buffer.from("synthetic archive for publication protocol tests");
  fs.writeFileSync(path.join(directory, name), bytes);
  fs.writeFileSync(path.join(directory, name + ".sha256"), hash(bytes) + "  " + name + "\n");
  const state = { release: null, assets: [], mutations: [], downloads: [], remoteCommit: "a".repeat(40), refReads: 0 };
  const repos = {
    async getReleaseByTag() {
      if (!state.release) throw Object.assign(new Error("Not Found"), { status: 404 });
      return { data: state.release };
    },
    async createRelease(args) {
      state.mutations.push(["create", args]);
      state.release = { id: 7, html_url: "https://github.com/GuanceCloud/datakit-windows-desktop/releases/tag/" + tag, ...args };
      return { data: state.release };
    },
    async listReleaseAssets() { return { data: state.assets }; },
    async uploadReleaseAsset(args) {
      if (state.failUpload === args.name) throw new Error("Upload interrupted");
      state.mutations.push(["upload", args.name]);
      const asset = { id: state.assets.length + 1, name: args.name, size: args.data.length,
        state: "uploaded", digest: "sha256:" + hash(args.data) };
      state.assets.push(asset);
      return { data: asset };
    },
    async getReleaseAsset({ asset_id, headers }) {
      assert.equal(headers.accept, "application/octet-stream");
      const asset = state.assets.find((item) => item.id === asset_id);
      return { data: fs.readFileSync(path.join(directory, asset.name)) };
    },
    async updateRelease(args) {
      state.mutations.push(["publish", args]);
      Object.assign(state.release, args);
      return { data: state.release };
    },
  };
  const github = { rest: { repos, git: {
    async getRef() {
      state.refReads++;
      const sha = state.moveTag && state.refReads > 1 ? "b".repeat(40) : state.remoteCommit;
      return { data: { object: { type: state.annotated ? "tag" : "commit", sha } } };
    },
    async getTag() { return { data: { object: { type: "commit", sha: state.remoteCommit } } }; },
  } }, async paginate(fn, args) { return (await fn(args)).data; } };
  const options = { github, owner: "GuanceCloud", repo: "datakit-windows-desktop", tag,
    expectedCommit: "a".repeat(40), directory, log() {}, fetchImpl: async (url, init) => {
      assert.equal(init.headers, undefined);
      assert.match(url, new RegExp("/" + tag + "/"));
      state.downloads.push(url);
      if (state.publicFailure) return new Response("unavailable", { status: 503 });
      return new Response(fs.readFileSync(path.join(directory, url.split("/").pop())));
    } };
  return { directory, name, state, options, repos };
}

test("creates a draft, uploads both files, publishes and verifies public URLs", async (t) => {
  const f = fixture(t);
  const result = await publishElectronRuntime(f.options);
  assert.deepEqual(f.state.mutations.map(([name]) => name), ["create", "upload", "upload", "publish"]);
  assert.equal(f.state.mutations[0][1].draft, true);
  assert.equal(f.state.mutations[0][1].prerelease, true);
  assert.equal(f.state.mutations[3][1].make_latest, "false");
  assert.equal(result.assets.length, 2);
  assert.equal(f.state.downloads.length, 2);
});

test("vcpkg stable tags and annotated tags are supported", async (t) => {
  const f = fixture(t, "vcpkg_0.1.0");
  f.state.annotated = true;
  await publishElectronRuntime(f.options);
  assert.equal(f.state.mutations[0][1].prerelease, false);
});

test("a successful retry reuses identical bytes without changing release metadata", async (t) => {
  const f = fixture(t);
  await publishElectronRuntime(f.options);
  f.state.mutations.length = 0;
  // Older GitHub assets may lack a digest: verify their downloaded bytes instead.
  delete f.state.assets[0].digest;
  await publishElectronRuntime(f.options);
  assert.deepEqual(f.state.mutations, []);
});

test("an interrupted upload leaves a draft and resumes only the missing file", async (t) => {
  const f = fixture(t);
  f.state.failUpload = f.name + ".sha256";
  await assert.rejects(publishElectronRuntime(f.options), /Upload interrupted/);
  assert.equal(f.state.release.draft, true);
  f.state.failUpload = undefined;
  f.state.mutations.length = 0;
  await publishElectronRuntime(f.options);
  assert.deepEqual(f.state.mutations.map(([name]) => name), ["upload", "publish"]);
});

test("conflicting remote bytes are rejected before any upload", async (t) => {
  const f = fixture(t);
  await publishElectronRuntime(f.options);
  f.state.mutations.length = 0;
  f.state.assets[1].digest = "sha256:" + "0".repeat(64);
  f.state.assets.shift();
  await assert.rejects(publishElectronRuntime(f.options), /different bytes/);
  assert.deepEqual(f.state.mutations, []);
});

test("invalid checksum, malformed tag and moved tag fail before publication", async (t) => {
  const f = fixture(t);
  await assert.rejects(publishElectronRuntime({ ...f.options, tag: "nuget_0.1.0-alpha.7" }), /Invalid SDK/);
  assert.equal(f.state.refReads, 0);
  await assert.rejects(publishElectronRuntime({ ...f.options, tag: "vcpkg_01.0.0" }), /Invalid SDK/);
  f.state.remoteCommit = "b".repeat(40);
  await assert.rejects(publishElectronRuntime(f.options), /no longer matches/);
  f.state.remoteCommit = f.options.expectedCommit;
  fs.appendFileSync(path.join(f.directory, f.name), "tampered");
  await assert.rejects(publishElectronRuntime(f.options), /checksum mismatch/);
  assert.deepEqual(f.state.mutations, []);
});

test("a tag moved during upload prevents the draft from being published", async (t) => {
  const f = fixture(t);
  f.state.moveTag = true;
  await assert.rejects(publishElectronRuntime(f.options), /no longer matches/);
  assert.equal(f.state.release.draft, true);
});

test("permission failures do not create a release and unrelated drafts stay private", async (t) => {
  const f = fixture(t);
  const original = f.repos.getReleaseByTag;
  f.repos.getReleaseByTag = async () => { throw Object.assign(new Error("Forbidden"), { status: 403 }); };
  await assert.rejects(publishElectronRuntime(f.options), /Forbidden/);
  f.repos.getReleaseByTag = original;
  f.state.release = { id: 10, draft: true, body: "Someone else's release notes" };
  await assert.rejects(publishElectronRuntime(f.options), /not owned/);
  assert.deepEqual(f.state.mutations, []);
});

test("public download failure marks verification failed and can be retried", async (t) => {
  const f = fixture(t);
  f.state.publicFailure = true;
  await assert.rejects(publishElectronRuntime(f.options), /Public Release download failed/);
  f.state.publicFailure = false;
  f.state.mutations.length = 0;
  await publishElectronRuntime(f.options);
  assert.deepEqual(f.state.mutations, []);
});
