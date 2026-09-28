"use strict";
const fs = require("node:fs");
const path = require("node:path");
const { createHash } = require("node:crypto");
const hash = (bytes) => createHash("sha256").update(bytes).digest("hex");

async function publishElectronRuntime({ github, owner, repo, tag, expectedCommit, directory,
  fetchImpl = globalThis.fetch, log = console.log }) {
  const match = /^vcpkg_((?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)(?:-(?:alpha|beta)\.[1-9]\d*)?)$/.exec(tag);
  if (!match || !/^[a-f0-9]{40}$/.test(expectedCommit)) throw new Error("Invalid SDK release tag or commit");
  const archives = ["x64", "x86", "arm64"].flatMap((arch) =>
    ["runtime", "replay"].map((kind) => `guance-electron-${kind}-${match[1]}-win32-${arch}.tar.gz`));
  const names = archives.flatMap((name) => [name, name + ".sha256"]);
  if (fs.readdirSync(directory).sort().join() !== [...names].sort().join()) throw new Error("Expected all three base and Replay archives with checksums (x64, x86, arm64)");
  const local = names.map((filename) => {
    const file = path.join(directory, filename);
    const stat = fs.lstatSync(file);
    if (!stat.isFile() || stat.size > (filename.endsWith(".sha256") ? 4096 : 256 * 1024 * 1024)) throw new Error("Invalid release asset: " + filename);
    const data = fs.readFileSync(file);
    return { name: filename, data, sha256: hash(data) };
  });
  for (let index = 0; index < local.length; index += 2) {
    if (local[index + 1].data.toString("utf8").trim() !== `${local[index].sha256}  ${local[index].name}`) throw new Error("Runtime archive checksum mismatch: " + local[index].name);
  }
  const api = github.rest.repos;
  const scope = { owner, repo };
  async function verifyTag() {
    let object = (await github.rest.git.getRef({ ...scope, ref: "tags/" + tag })).data.object;
    for (let depth = 0; object.type === "tag" && depth < 5; depth++) {
      object = (await github.rest.git.getTag({ ...scope, tag_sha: object.sha })).data.object;
    }
    if (object.type !== "commit" || object.sha !== expectedCommit) throw new Error("Remote SDK tag no longer matches the built commit");
  }
  await verifyTag();
  const marker = `<!-- electron-runtime:${tag}:${expectedCommit} -->`;
  let release;
  try { release = (await api.getReleaseByTag({ ...scope, tag })).data; }
  catch (error) {
    if (error.status !== 404) throw error;
    // verifyTag requires an existing tag at expectedCommit. target_commitish is
    // only needed to create a tag, and can require workflow-write authorization
    // for commits whose workflows differ from the default branch.
    release = (await api.createRelease({ ...scope, tag_name: tag,
      name: tag, draft: true, prerelease: match[1].includes("-"), make_latest: "false",
      body: `Windows x64 / x86 / arm64 Electron runtimes for SDK ${match[1]}. Requires the matching architecture of Microsoft Visual C++ v14 Redistributable and Universal CRT.\n\n${marker}` })).data;
  }
  if (release.draft && !release.body?.includes(marker)) throw new Error("Existing release draft is not owned by this runtime publication");
  const assets = await github.paginate(api.listReleaseAssets, { ...scope, release_id: release.id, per_page: 100 });
  async function verifyAsset(asset, file) {
    if (asset.state !== "uploaded" || asset.size !== file.data.length) throw new Error("Incomplete or conflicting Release asset: " + file.name);
    let digest = asset.digest;
    if (!digest) {
      const result = await api.getReleaseAsset({ ...scope, asset_id: asset.id, headers: { accept: "application/octet-stream" } });
      digest = "sha256:" + hash(Buffer.from(result.data));
    }
    if (digest !== "sha256:" + file.sha256) throw new Error("Existing Release asset has different bytes: " + file.name);
  }
  // Check all existing files before uploading any missing ones. Never delete or clobber.
  for (const file of local) {
    const existing = assets.find((asset) => asset.name === file.name);
    if (existing) await verifyAsset(existing, file);
  }
  for (const file of local) {
    if (assets.some((asset) => asset.name === file.name)) { log("Reusing " + file.name); continue; }
    const asset = (await api.uploadReleaseAsset({ ...scope, release_id: release.id, name: file.name,
      data: file.data, headers: { "content-type": file.name.endsWith(".sha256") ? "text/plain" : "application/gzip" } })).data;
    await verifyAsset(asset, file);
    log("Uploaded " + file.name);
  }
  await verifyTag();
  if (release.draft) {
    release = (await api.updateRelease({ ...scope, release_id: release.id, draft: false, make_latest: "false" })).data;
  }
  // Exercise the same public download URLs used by the adapter, without credentials.
  for (const file of local) {
    const url = `https://github.com/${owner}/${repo}/releases/download/${encodeURIComponent(tag)}/${file.name}`;
    const response = await fetchImpl(url, { signal: AbortSignal.timeout(120000) });
    if (!response.ok) throw new Error(`Public Release download failed (${response.status}): ${file.name}`);
    if (hash(Buffer.from(await response.arrayBuffer())) !== file.sha256) throw new Error("Public Release download checksum mismatch: " + file.name);
  }
  return { tag, url: release.html_url, assets: names };
}
module.exports = { publishElectronRuntime };
