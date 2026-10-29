// Usage: node check_replay_capture.mjs <decoded-capture.json> [webclient-root]
// Consumes actual HTTP captures: [{segment: {view: {id}, records: [...]}}].
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { stripTypeScriptTypes } from 'node:module';

const args = process.argv.slice(2);
const singleWindow = args.includes('--single-window');
const [capturePath, frontendRoot] = args.filter(arg => arg !== '--single-window');
assert(capturePath, 'A decoded HTTP capture is required');
const segments = JSON.parse(fs.readFileSync(capturePath, 'utf8')).filter(item => item.segment);
assert(segments.length > 0, 'No replay segments captured');
let generateTextStyle;
if (frontendRoot) {
  const sourcePath = path.join(frontendRoot, 'src/business/Rum/SessionReplay/MobileSessionReplay/generalStyle.ts');
  const source = stripTypeScriptTypes(fs.readFileSync(sourcePath, 'utf8'));
  ({ generateTextStyle } = await import(`data:text/javascript;base64,${Buffer.from(source).toString('base64')}`));
}
const views = new Map();
let textCount = 0;
for (const {segment} of segments) {
  const records = views.get(segment.view.id) || [];
  records.push(...segment.records);
  views.set(segment.view.id, records);
  assert(!JSON.stringify(segment.records).includes('synthetic-qt-secret-'), 'Private acceptance input leaked');
  for (const record of segment.records) {
    for (const frame of record.data?.wireframes || []) {
      if (frame.type !== 'text') continue;
      textCount++;
      assert(frame.textStyle, 'Text wireframe is missing textStyle');
      assert(Number.isFinite(frame.textStyle.size) && frame.textStyle.size > 0, 'Invalid font size');
      assert(typeof frame.textStyle.family === 'string' && frame.textStyle.family, 'Missing font family');
      assert(typeof frame.textStyle.color === 'string' && frame.textStyle.color, 'Missing text color');
      if (generateTextStyle) assert.doesNotThrow(() => generateTextStyle(frame));
    }
  }
}
assert(textCount > 0, 'No Qt text wireframes captured');
let nativeViews = 0;
for (const records of views.values()) {
  if (!records.some(record => record.data?.wireframes?.some(frame => frame.type === 'text'))) continue;
  nativeViews++;
  assert(records.some(record => record.type === 4 && record.data.width > 0 && record.data.height > 0),
         'Qt view is missing viewport Meta data');
  if (singleWindow) {
    const sources = new Set(records.filter(record => record.type === 4 &&
      ['qt_widgets', 'qt_qml', 'qt_window'].includes(record.data?.href)).map(record => record.data.href));
    assert(sources.size === 1, `Different Qt windows overwrite one View: ${[...sources].join(', ')}`);
  }
}
console.log(JSON.stringify({segments: segments.length, nativeViews, textCount, frontendRendererChecked: !!generateTextStyle, singleWindowChecked: singleWindow}));
