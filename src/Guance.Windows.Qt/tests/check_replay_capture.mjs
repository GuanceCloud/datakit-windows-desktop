// Usage: node check_replay_capture.mjs <capture.json> [webclient-root] [--single-window] [--mouse] [--visual] [--metrics <file>] [--baseline-metrics <file>]
// Consumes actual HTTP captures: [{segment: {view: {id}, records: [...]}}].
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { stripTypeScriptTypes } from 'node:module';

const args = process.argv.slice(2);
const singleWindow = args.includes('--single-window');
const mouse = args.includes('--mouse');
const visual = args.includes('--visual');
const options = new Map();
const positional = [];
for (let index = 0; index < args.length; index++) {
  if (['--metrics', '--baseline-metrics'].includes(args[index])) {
    const name = args[index];
    assert(args[index + 1] && !args[index + 1].startsWith('--'), `${name} requires a file`);
    options.set(name, args[++index]);
  } else if (!['--single-window', '--mouse', '--visual'].includes(args[index])) positional.push(args[index]);
}
const [capturePath, frontendRoot] = positional;
const metrics = options.has('--metrics') ? JSON.parse(fs.readFileSync(options.get('--metrics'), 'utf8')) : undefined;
assert(capturePath, 'A decoded HTTP capture is required');
const capture = JSON.parse(fs.readFileSync(capturePath, 'utf8'));
for (const item of capture) if (item.upstreamStatus !== undefined) assert.equal(item.upstreamStatus, 200);
const segments = capture.filter(item => item.segment);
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
  const serializedRecords = JSON.stringify(segment.records);
  assert(!serializedRecords.includes('synthetic-qt-secret-'), 'Private acceptance input leaked');
  assert(!serializedRecords.includes('synthetic-qt-hidden-child'), 'Hidden acceptance child leaked');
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
const visualSizes = new Map();
let visualScaleFrames = 0;
for (const records of views.values()) {
  if (!records.some(record => record.data?.wireframes?.some(frame => frame.type === 'text'))) continue;
  nativeViews++;
  const firstSnapshot = records.filter(record => record.type === 10)
    .sort((a, b) => a.timestamp - b.timestamp)[0];
  const initialRoot = firstSnapshot?.data?.wireframes?.[0];
  assert(initialRoot?.width > 0 && initialRoot?.height > 0,
    'Native View starts with an empty snapshot that cannot initialize the player viewport');
  assert(records.some(record => record.type === 4 && record.data.width > 0 && record.data.height > 0),
         'Qt view is missing viewport Meta data');
  if (mouse) {
    const metas = records.filter(record => record.type === 4);
    const width = Math.max(...metas.map(record => record.data.width));
    const height = Math.max(...metas.map(record => record.data.height));
    for (const {data} of records.filter(record => record.type === 11 && record.data?.source === 9)) {
      assert(data.x <= width && data.y <= height, 'Mouse position falls outside the replay viewport');
    }
    const focus = records.filter(record => record.type === 6 && typeof record.data?.has_focus === 'boolean')
      .sort((a, b) => a.timestamp - b.timestamp);
    for (const pointer of records.filter(record => record.type === 11 && record.data?.source === 9)) {
      const active = focus.filter(record => record.timestamp <= pointer.timestamp).at(-1);
      assert(active?.data.has_focus, 'Native pointer has no active View interval for overlapping Browser playback');
    }
  }
  if (singleWindow) {
    const sources = new Set(records.filter(record => record.type === 4 &&
      ['qt_widgets', 'qt_qml', 'qt_window'].includes(record.data?.href)).map(record => record.data.href));
    assert(sources.size === 1, `Different Qt windows overwrite one View: ${[...sources].join(', ')}`);
  }
  if (visual) {
    let frameworkSnapshotSeen = false;
    for (const record of [...records].sort((a, b) => a.timestamp - b.timestamp)) {
      if (record.type !== 10) continue;
      const frames = record.data?.wireframes || [];
      if (frames.some(frame => frame.type === 'text')) frameworkSnapshotSeen = true;
      if (frameworkSnapshotSeen) assert(!frames.some(frame => frame.type === 'placeholder' && frame.label === 'Window'),
        'Native Window placeholder overwrites a Qt snapshot');
    }
    for (const meta of records.filter(record => record.type === 4 && ['qt_widgets', 'qt_qml'].includes(record.data?.href))) {
      const snapshot = records.find(record => record.type === 10 && record.timestamp === meta.timestamp &&
        record.data?.wireframes?.[0]?.type === 'shape');
      assert(snapshot?.data.wireframes.length, 'Viewport Meta has no matching snapshot');
      const frames = snapshot.data.wireframes;
      const root = frames[0];
      assert.equal(root.x, 0, 'Snapshot root moves with screen coordinates');
      assert.equal(root.y, 0, 'Snapshot root moves with screen coordinates');
      assert.equal(root.width, meta.data.width, 'Viewport width does not match window');
      assert.equal(root.height, meta.data.height, 'Viewport height does not match window');
      const sizes = visualSizes.get(meta.data.href) || new Set();
      sizes.add(`${root.width}x${root.height}`);
      visualSizes.set(meta.data.href, sizes);
      if (meta.data.href === 'qt_widgets') {
        assert.equal(root.shapeStyle.backgroundColor, '#123456', 'Widget color is not CSS RGB');
      } else {
        const background = frames.find(frame => frame.shapeStyle?.backgroundColor === '#f5f7fb');
        assert.equal(background?.width, root.width, 'QML background width lags the viewport resize');
        assert.equal(background?.height, root.height, 'QML background height lags the viewport resize');
        for (const frame of frames.filter(frame => frame.type === 'text')) {
          assert.equal(frame.shapeStyle.backgroundColor, 'transparent', 'Text foreground painted as background');
        }
        assert(frames.some(frame => frame.shapeStyle?.backgroundColor === '#f5f7fb'), 'QML root fill lost');
        const colorProbe = frames.find(frame => frame.shapeStyle?.backgroundColor === '#12345680');
        assert(colorProbe, 'RGBA color fixture missing or alpha channel is misplaced');
        assert.equal(colorProbe.x, 400);
        assert.equal(colorProbe.y, 170);
        assert.equal(colorProbe.width, 120, 'QML scale is missing from width');
        assert.equal(colorProbe.height, 60, 'QML scale is missing from height');
        const textProbe = frames.find(frame => frame.textStyle?.color === '#a1b2c380');
        assert(textProbe, 'Text alpha fixture missing');
        assert.equal(textProbe.textStyle.size, 15, 'QML scale is missing from font size');
        visualScaleFrames++;
      }
    }
  }
}
if (visual) {
  const expected = [['qt_widgets', ['1120x820', '960x700']], ['qt_qml', ['620x520', '760x600']]];
  if (metrics) {
    assert.equal(metrics.visualCheckpoints?.length, 4, 'Missing actual window geometry checkpoints');
    const metas = segments.flatMap(item => item.segment.records).filter(record => record.type === 4);
    for (const [source, sizes] of expected) {
      for (const requested of sizes) {
        const checkpoint = metrics.visualCheckpoints.find(item => item.source === source &&
          `${item.requestedWidth}x${item.requestedHeight}` === requested);
        assert(checkpoint, `Missing requested ${source} checkpoint ${requested}`);
        assert(checkpoint.width > 0 && checkpoint.height > 0 && checkpoint.devicePixelRatio > 0);
        assert(metas.some(meta => meta.data.href === source && meta.data.width === checkpoint.width &&
          meta.data.height === checkpoint.height && Math.abs(meta.timestamp - checkpoint.timestamp) <= 1000),
        `Replay does not match actual ${source} window geometry at ${requested}`);
      }
    }
    if (options.has('--baseline-metrics')) {
      const baseline = JSON.parse(fs.readFileSync(options.get('--baseline-metrics'), 'utf8'));
      assert.equal(Number(baseline.requestedScaleFactor), 1, 'DPR baseline must use QT_SCALE_FACTOR=1');
      for (const kind of ['widgetsDpi', 'qmlDpi']) {
        const expectedDpr = baseline[kind].devicePixelRatio * Number(metrics.requestedScaleFactor);
        assert(Math.abs(metrics[kind].devicePixelRatio - expectedDpr) < 0.001, `${kind} effective DPR is incorrect`);
      }
    }
  } else {
    for (const [source, sizes] of expected) {
      for (const size of sizes) assert(visualSizes.get(source)?.has(size), `Missing ${source} resize checkpoint ${size}`);
    }
  }
  assert(visualScaleFrames > 0, 'No scaled QML snapshots checked');
}
console.log(JSON.stringify({segments: segments.length, nativeViews, textCount, mouseDown, mouseUp,
  frontendRendererChecked: !!generateTextStyle, singleWindowChecked: singleWindow, visualScaleFrames,
  actualGeometryChecked: visual && !!metrics, devicePixelRatio: metrics?.widgetsDpi?.devicePixelRatio}));
