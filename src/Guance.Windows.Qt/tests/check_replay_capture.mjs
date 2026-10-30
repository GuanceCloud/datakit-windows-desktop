// Usage: node check_replay_capture.mjs <decoded-capture.json> [webclient-root]
// Consumes actual HTTP captures: [{segment: {view: {id}, records: [...]}}].
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { stripTypeScriptTypes } from 'node:module';

const args = process.argv.slice(2);
const singleWindow = args.includes('--single-window');
const mouse = args.includes('--mouse');
const [capturePath, frontendRoot] = args.filter(arg => !['--single-window', '--mouse'].includes(arg));
assert(capturePath, 'A decoded HTTP capture is required');
const segments = JSON.parse(fs.readFileSync(capturePath, 'utf8')).filter(item => item.segment);
assert(segments.length > 0, 'No replay segments captured');
let generateTextStyle;
let convertPointer;
if (frontendRoot) {
  const sourcePath = path.join(frontendRoot, 'src/business/Rum/SessionReplay/MobileSessionReplay/generalStyle.ts');
  const source = stripTypeScriptTypes(fs.readFileSync(sourcePath, 'utf8'));
  ({ generateTextStyle } = await import(`data:text/javascript;base64,${Buffer.from(source).toString('base64')}`));
  if (mouse) {
    const transformerSource = fs.readFileSync(path.join(frontendRoot,
      'src/business/Rum/SessionReplay/MobileSessionReplay/transformers.ts'), 'utf8');
    const pointerFunction = transformerSource.slice(transformerSource.indexOf('export const makeMobileIncrementalEvent ='),
      transformerSource.indexOf('export const makeMetaEvent ='));
    const js = stripTypeScriptTypes(pointerFunction.replace('export const ', 'const '), {mode: 'transform'});
    // Enum sentinels isolate this pure converter from the frontend's DOM/API imports.
    // The conversion logic itself is loaded unchanged from the frontend source.
    const enums = name => new Proxy({}, {get: (_, key) => Symbol.for(`${name}.${String(key)}`)});
    convertPointer = new Function('MobileIncrementalSource', 'IncrementalSource', 'MouseInteractions', 'PointerTypes',
      'EventType', `${js}; return makeMobileIncrementalEvent;`)(
      {Mutation: 0, Touch: 2, ViewportResize: 4, PointerInteraction: 9},
      enums('source'), enums('interaction'), enums('pointer'), enums('event'));
  }
}
const views = new Map();
let textCount = 0;
let mouseDown = 0;
let mouseUp = 0;
for (const {segment} of segments) {
  const records = views.get(segment.view.id) || [];
  records.push(...segment.records);
  views.set(segment.view.id, records);
  assert(!JSON.stringify(segment.records).includes('synthetic-qt-secret-'), 'Private acceptance input leaked');
  for (const record of segment.records) {
    if (record.type === 11 && record.data?.source === 9 && record.data.pointerType === 'mouse') {
      const data = record.data;
      assert(['down', 'up'].includes(data.pointerEventType), 'Unexpected mouse interaction');
      assert(Number.isFinite(data.x) && Number.isFinite(data.y) && data.x >= 0 && data.y >= 0,
        'Invalid mouse position');
      assert(Number.isInteger(data.pointerId) && data.pointerId >= 0, 'Invalid mouse pointer id');
      if (data.pointerEventType === 'down') mouseDown++; else mouseUp++;
      if (convertPointer) {
        const converted = convertPointer(segment.view.id, record, 'acceptance');
        assert.equal(converted?.data.source, Symbol.for('source.MouseInteraction'));
        assert.equal(converted.data.pointerType, Symbol.for('pointer.Mouse'));
        assert.equal(converted.data.type, Symbol.for(data.pointerEventType === 'down'
          ? 'interaction.TouchStart' : 'interaction.TouchEnd'));
        assert.equal(converted.data.x, data.x);
        assert.equal(converted.data.y, data.y);
      }
    }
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
if (mouse) {
  assert(mouseDown > 0 && mouseUp > 0, 'Mouse down/up interactions were not captured');
  assert.equal(mouseDown, mouseUp, 'Mouse down/up count mismatch in complete capture');
}
let nativeViews = 0;
for (const records of views.values()) {
  if (!records.some(record => record.data?.wireframes?.some(frame => frame.type === 'text'))) continue;
  nativeViews++;
  assert(records.some(record => record.type === 4 && record.data.width > 0 && record.data.height > 0),
         'Qt view is missing viewport Meta data');
  if (mouse) {
    const metas = records.filter(record => record.type === 4);
    const width = Math.max(...metas.map(record => record.data.width));
    const height = Math.max(...metas.map(record => record.data.height));
    for (const {data} of records.filter(record => record.type === 11 && record.data?.source === 9)) {
      assert(data.x <= width && data.y <= height, 'Mouse position falls outside the replay viewport');
    }
  }
  if (singleWindow) {
    const sources = new Set(records.filter(record => record.type === 4 &&
      ['qt_widgets', 'qt_qml', 'qt_window'].includes(record.data?.href)).map(record => record.data.href));
    assert(sources.size === 1, `Different Qt windows overwrite one View: ${[...sources].join(', ')}`);
  }
}
console.log(JSON.stringify({segments: segments.length, nativeViews, textCount, mouseDown, mouseUp,
  frontendRendererChecked: !!generateTextStyle, singleWindowChecked: singleWindow}));
