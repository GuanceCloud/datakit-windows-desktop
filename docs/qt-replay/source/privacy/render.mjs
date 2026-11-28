import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';
import { pathToFileURL } from 'node:url';
import { createHash } from 'node:crypto';

const [raw, runtime, report] = process.argv.slice(2);
if (!report) throw Error('Usage: node render.mjs raw-directory renderer.html report-directory');
const {chromium} = createRequire(import.meta.url)('playwright-core');
function evidence(bytes, ext) {
  const hash = createHash('sha256').update(bytes).digest('hex');
  const relative = `evidence/${hash.slice(0,2)}/${hash}.${ext}`;
  const dest = path.join(report, relative);
  fs.mkdirSync(path.dirname(dest), {recursive:true});
  if (fs.existsSync(dest)) assert(fs.readFileSync(dest).equals(bytes));
  else fs.writeFileSync(dest, bytes, {flag:'wx'});
  return relative;
}
function verifyScene(entry) {
  const {group, value, wireframes} = entry;
  const hidden = group === 'hidden' && value === 'true';
  const maskText = group === 'default' || (group === 'text' && value === 'maskAll');
  const maskInput = maskText || (group === 'text' && value !== 'allow');
  const text = wireframes.filter(f => f.type === 'text').map(f => f.text);
  assert(!JSON.stringify(wireframes).includes('DemoPass07'));
  if (hidden) {
    assert.equal(wireframes.filter(f => f.type === 'placeholder' && f.label === 'Hidden').length, 1);
    assert.equal(text.length, 0);
  } else {
    assert.equal(text.length, 4);
    for (const label of ['Travel card', 'Confirm']) assert.equal(text.includes(label), !maskText);
    assert.equal(text.includes('Oslo-42'), !maskInput);
    assert(text.some(t => /^[*●•]+$/.test(t)));
  }
  for (const width of [40,112]) {
    const frames = wireframes.filter(f => f.width === width && (f.type === 'image' || f.label === 'Image'));
    if (hidden) { assert.equal(frames.length, 0); continue; }
    const masked = group === 'default' || (group === 'image' && (value === 'maskAll' || (value === 'maskLargeOnly' && width === 112)));
    assert.equal(frames.length, 1);
    assert.equal(frames[0].type, masked ? 'placeholder' : 'image');
    if (!masked) assert(Buffer.from(frames[0].base64, 'base64').subarray(1,4).equals(Buffer.from('PNG')));
  }
}

function verifySingleInput(capture) {
  assert.deepEqual(capture.cases.map(c => c.value), ['initial', 'edited']);
  const fieldIds = capture.cases.map(({group, value, wireframes}) => {
    assert.equal(group, 'singleInput');
    const edited = value === 'edited';
    const text = wireframes.filter(f => f.type === 'text');
    assert.equal(text.length, 4, 'Expected both field labels and both field values');
    for (const label of ['Public input', 'Masked input']) assert(text.some(f => f.text === label));
    const publicField = text.find(f => f.text === (edited ? '2048' : 'Oslo-42'));
    const maskedField = text.find(f => f.text === (edited ? '***' : '********'));
    assert(publicField && maskedField && publicField.y < maskedField.y, 'Incorrect sibling field masking');
    for (const secret of ['Ticket-381', '763']) assert(!JSON.stringify(wireframes).includes(secret), 'Private value leaked');
    return [publicField.id, maskedField.id];
  });
  assert.deepEqual(fieldIds[0], fieldIds[1], 'Edits should update the same two controls');
}

const rows = [];
const browser = await chromium.launch({channel:'msedge',headless:true});
try {
  const page = await browser.newPage({viewport:{width:400,height:240},deviceScaleFactor:1});
  await page.goto(pathToFileURL(path.resolve(runtime)).href);
  for (const kit of ['qt6','qt5']) for (const family of ['widgets','qml']) {
    const dir = path.join(raw, kit, family);
    const capture = JSON.parse(fs.readFileSync(path.join(dir,'verified.json')));
    const singleInput = JSON.parse(fs.readFileSync(path.join(dir,'single-input.json')));
    assert.equal(singleInput.family, family);
    assert.equal(singleInput.qtVersion, capture.qtVersion);
    assert.equal(singleInput.width, capture.width);
    assert.equal(singleInput.height, capture.height);
    verifySingleInput(singleInput);
    assert.equal(capture.cases.length,12);
    capture.cases.forEach(verifyScene);
    for (const entry of [...capture.cases, ...singleInput.cases]) {
      const filename = entry.group === 'singleInput' ? `single-input-${entry.value}.png` : 'original.png';
      const original = evidence(fs.readFileSync(path.join(dir, filename)), 'png');
      const scene = {qtVersion:capture.qtVersion, family, width:capture.width, height:capture.height, ...entry};
      await page.evaluate(async scene => {
        window.renderScene(scene);
        const root = document.querySelector('#scene');
        await Promise.all(Array.from(root.querySelectorAll('img'), image => image.decode()));
        await document.fonts.ready;
        const press = scene.pointerRecords?.find(r => r.data.pointerEventType === 'down');
        if (press) {
          const dot = document.createElement('span');
          dot.style.cssText = 'position:absolute;z-index:2147483647;width:18px;height:18px;transform:translate(-50%,-50%);border:2px solid #ad2662;background:#fd44894d;border-radius:50%;box-sizing:border-box';
          dot.style.left = press.data.x + 'px';
          dot.style.top = press.data.y + 'px';
          root.append(dot);
        }
      }, scene);
      const screenshot = evidence(await page.locator('#scene').screenshot(), 'png');
      rows.push({qtVersion:capture.qtVersion, family, group:entry.group, value:entry.value, original,
        replay:screenshot, scene:evidence(Buffer.from(JSON.stringify(scene)), 'json'),
        ...(entry.pointerRecords ? {pointerEventCount:entry.pointerRecords.length} : {})});
    }
  }
} finally { await browser.close(); }
fs.writeFileSync(path.join(raw,'results.json'), JSON.stringify(rows,null,2));
