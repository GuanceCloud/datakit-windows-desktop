import assert from 'node:assert/strict';
import fs from 'node:fs';

const [capturePath, ...flags] = process.argv.slice(2);
assert(capturePath, 'A decoded Qt WebEngine HTTP capture is required');
const metricsIndex = flags.indexOf('--metrics');
const metrics = metricsIndex >= 0 ? JSON.parse(fs.readFileSync(flags[metricsIndex + 1], 'utf8')) : undefined;
const capture = JSON.parse(fs.readFileSync(capturePath, 'utf8'));
const normalize = value => value.replaceAll('-', '');
const segments = capture.filter(item => item.segment).map(item => item.segment);
assert(segments.length, 'No replay segments');
for (const item of capture) {
  if (item.upstreamStatus !== undefined) assert.equal(item.upstreamStatus, 200);
}
const allowInput = flags.includes('--allow-input');
if (!allowInput) assert(!JSON.stringify(segments).includes('synthetic-web-secret-'), 'Private Web input leaked into replay');
const webSegments = segments.filter(segment => segment.records.some(record => record.type === 2));
assert(webSegments.length, 'No real Browser full DOM snapshot');
const webViews = new Set(webSegments.map(segment => segment.view.id));
for (const segment of segments.filter(segment => webViews.has(segment.view.id))) {
  const uniqueRecords = new Set();
  for (const record of segment.records) {
    // Focus may be emitted by distinct browser lifecycle notifications in the
    // same millisecond. Check recorder DOM/input payloads for bridge fan-out.
    if (record.type !== 2 && record.type !== 3) continue;
    const serialized = JSON.stringify(record);
    assert(!uniqueRecords.has(serialized), 'Duplicate Browser record within one replay segment');
    uniqueRecords.add(serialized);
  }
}
const results = [];
function walk(node, visit) {
  visit(node);
  for (const child of node.childNodes || []) walk(child, visit);
}
for (const view of webViews) {
  const owned = segments.filter(segment => segment.view.id === view);
  const records = owned.flatMap(segment => segment.records);
  const slot = records[0].slotId;
  assert.match(slot || '', /^\d+$/, 'WebView records need a native slot');
  for (const record of records) assert.equal(record.slotId, slot, 'Slot changed within a Web View');
  const nativeFrames = segments.flatMap(segment => segment.records)
    .flatMap(record => record.data?.wireframes || []);
  const slotFrames = nativeFrames.filter(frame => frame.type === 'webview' && frame.slotId === slot);
  assert(slotFrames.length, 'Native snapshots have no matching WebView region');
  for (const frame of slotFrames) {
    assert.equal(String(frame.id), slot, 'Player binds the WebView root by wireframe ID');
    assert(frame.width > 0 && frame.height > 0 && frame.x >= 0 && frame.y >= 0);
  }
  const sessionIds = new Set(owned.map(segment => normalize(segment.session.id)));
  assert.equal(sessionIds.size, 1);
  const lines = capture.flatMap(item => (item.lines || '').split('\n'));
  const webViewLines = lines.filter(line => line.startsWith('view,') && line.includes(`view_id=${view},`) &&
    line.includes(`session_id=${[...sessionIds][0]},`) && line.includes('source=browser'));
  assert(webViewLines.length, 'Browser RUM View and replay must share View/Native Session IDs');
  assert(webViewLines.every(line => /,is_web_view=true[, ]/.test(line)), 'Missing WebView RUM marker');
  const hostIds = new Set(segments.filter(segment => sessionIds.has(normalize(segment.session.id)) &&
    segment.records.some(record => record.data?.wireframes?.some(frame => frame.type === 'webview' && frame.slotId === slot)))
    .map(segment => normalize(segment.view.id)));
  assert(webViewLines.some(line => {
    const host = line.match(/,webview_host_view_id=([a-f0-9-]+)[, ]/)?.[1];
    const containerTag = line.match(/,container=((?:\\.|[^ ,\\])+)[, ]/)?.[1];
    if (!host || !hostIds.has(normalize(host)) || !containerTag) return false;
    const container = JSON.parse(containerTag.replace(/\\([ ,=\\])/g, '$1'));
    return container.source === 'windows' && normalize(container.view_id) === normalize(host);
  }), 'Browser View must link to the native View that contains its slot');
  const nodes = new Map();
  for (const record of records.filter(record => record.type === 2)) {
    let count = 0;
    walk(record.data.node, node => { nodes.set(node.id, node); count++; });
    assert(count > 30, 'Empty/synthetic DOM does not satisfy real page acceptance');
  }
  const find = id => [...nodes.values()].find(node => node.attributes?.id === id);
  const input = find('private-input');
  const panel = find('scroll-panel');
  const button = find('fallback-action');
  assert(input && panel && button, 'Missing acceptance DOM controls');
  const runId = find('run-id')?.childNodes?.[0]?.textContent;
  if (allowInput) assert(runId, 'Missing acceptance run ID in DOM');
  assert.equal(input.attributes.value, allowInput ? `synthetic-web-secret-${runId}` : '***', 'Unexpected initial input value');
  assert([...nodes.values()].some(node => node.textContent === 'Qt WebEngine real DOM replay'));
  const incremental = records.filter(record => record.type === 3).map(record => record.data);
  const mutations = incremental.filter(data => data.source === 0);
  const added = mutations.flatMap(data => data.adds || []).find(add => add.node.attributes?.id === 'added-node');
  assert(added, 'Missing DOM insertion');
  assert(mutations.some(data => data.removes?.some(remove => remove.id === added.node.id)), 'Missing DOM removal');
  assert(mutations.some(data => data.attributes?.some(change => change.attributes.style?.includes('220, 252, 231'))),
    'Missing style mutation');
  assert(incremental.some(data => data.source === 3 && data.id === panel.id && data.y === 180), 'Missing element scroll');
  const editedValue = allowInput ? `synthetic-web-secret-edited-${runId}` : '***';
  assert(incremental.some(data => data.source === 5 && data.id === input.id && data.text === editedValue), 'Unexpected edited input value');
  const clicks = incremental.filter(data => data.source === 2 && data.id === button.id && data.type === 2);
  assert(clicks.length, 'Missing click on the DOM button');
  let mouseClick;
  if (flags.includes('--mouse')) {
    const down = records.find(record => record.type === 3 && record.data.source === 2 &&
      record.data.id === button.id && record.data.type === 1 && record.data.x > 0 && record.data.y > 0);
    assert(down, 'Real mouse down is required; script .click() is insufficient');
    // Fractional DPR/input rounding can shift a stationary release by one CSS
    // pixel. Still require the same DOM target and a tightly bounded position.
    const matchesPosition = record => record.type === 3 && record.data.source === 2 &&
      record.data.id === button.id && Math.abs(record.data.x - down.data.x) <= 1 &&
      Math.abs(record.data.y - down.data.y) <= 1;
    const up = records.find(record => matchesPosition(record) && record.data.type === 0 && record.timestamp >= down.timestamp);
    assert(up, 'Missing corresponding real mouse up');
    const click = records.find(record => matchesPosition(record) && record.data.type === 2 && record.timestamp >= up.timestamp);
    assert(click, 'Missing corresponding real mouse click');
    const viewport = records.filter(record => record.timestamp <= down.timestamp &&
      (record.type === 4 || (record.type === 3 && record.data.source === 4)))
      .sort((a, b) => a.timestamp - b.timestamp).at(-1)?.data;
    assert(viewport && down.data.x < viewport.width && down.data.y < viewport.height, 'Mouse position outside the Web viewport');
    if (metrics) {
      const bounds = metrics.webDpi.button;
      for (const event of [down, up, click]) {
        assert(event.data.x >= bounds.x && event.data.x <= bounds.x + bounds.width &&
          event.data.y >= bounds.y && event.data.y <= bounds.y + bounds.height, 'Mouse position misses the actual DOM button');
      }
    }
    mouseClick = {x: down.data.x, y: down.data.y, down: down.timestamp, up: up.timestamp, click: click.timestamp,
      upPosition: {x: up.data.x, y: up.data.y}, clickPosition: {x: click.data.x, y: click.data.y}};
  }
  if (metrics) {
    const web = metrics.webDpi;
    assert(web && web.width > 0 && web.height > 0, 'Missing actual Browser DPI/viewport metrics');
    assert(Math.abs(web.devicePixelRatio - metrics.widgetsDpi.devicePixelRatio) < 0.001,
      'Browser and containing Qt window use different effective DPR');
    assert(records.some(record => (record.type === 4 || (record.type === 3 && record.data.source === 4)) &&
      record.data.width === web.width && record.data.height === web.height), 'Browser replay viewport differs from the actual page');
    assert(slotFrames.some(frame => Math.abs(frame.width - web.outerWidth) <= 1 && Math.abs(frame.height - web.outerHeight) <= 1),
      'Native WebView region and Browser outer viewport use different coordinate units');
  }
  results.push({view, session: [...sessionIds][0], slot, nativeRegions: slotFrames.length,
    nodes: nodes.size, records: records.length, realMouse: flags.includes('--mouse'), mouseClick,
    actualDpiChecked: !!metrics, devicePixelRatio: metrics?.webDpi?.devicePixelRatio});
}
console.log(JSON.stringify({passed: true, results}, null, 2));
