import assert from 'node:assert/strict';
import fs from 'node:fs';

const [capturePath, ...flags] = process.argv.slice(2);
assert(capturePath, 'A decoded Qt WebEngine HTTP capture is required');
const capture = JSON.parse(fs.readFileSync(capturePath, 'utf8'));
const normalize = value => value.replaceAll('-', '');
const segments = capture.filter(item => item.segment).map(item => item.segment);
assert(segments.length, 'No replay segments');
for (const item of capture) {
  if (item.upstreamStatus !== undefined) assert.equal(item.upstreamStatus, 200);
}
assert(!JSON.stringify(segments).includes('synthetic-web-secret-'), 'Private Web input leaked into replay');
const webSegments = segments.filter(segment => segment.records.some(record => record.type === 2));
assert(webSegments.length, 'No real Browser full DOM snapshot');
const webViews = new Set(webSegments.map(segment => segment.view.id));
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
  assert(lines.some(line => line.startsWith('view,') && line.includes(`view_id=${view},`) &&
    line.includes(`session_id=${[...sessionIds][0]},`) && line.includes('source=browser')),
  'Browser RUM View and replay must share View/Native Session IDs');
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
  assert.equal(input.attributes.value, '***', 'Initial private input must be masked');
  assert([...nodes.values()].some(node => node.textContent === 'Qt WebEngine real DOM replay'));
  const incremental = records.filter(record => record.type === 3).map(record => record.data);
  const mutations = incremental.filter(data => data.source === 0);
  const added = mutations.flatMap(data => data.adds || []).find(add => add.node.attributes?.id === 'added-node');
  assert(added, 'Missing DOM insertion');
  assert(mutations.some(data => data.removes?.some(remove => remove.id === added.node.id)), 'Missing DOM removal');
  assert(mutations.some(data => data.attributes?.some(change => change.attributes.style?.includes('220, 252, 231'))),
    'Missing style mutation');
  assert(incremental.some(data => data.source === 3 && data.id === panel.id && data.y === 180), 'Missing element scroll');
  assert(incremental.some(data => data.source === 5 && data.id === input.id && data.text === '***'), 'Edited input is not masked');
  const clicks = incremental.filter(data => data.source === 2 && data.id === button.id && data.type === 2);
  assert(clicks.length, 'Missing click on the DOM button');
  if (flags.includes('--mouse')) {
    const down = incremental.find(data => data.source === 2 && data.id === button.id && data.type === 1 && data.x > 0 && data.y > 0);
    assert(down, 'Real mouse down is required; script .click() is insufficient');
    assert(incremental.some(data => data.source === 2 && data.id === button.id && data.type === 0 &&
      data.x === down.x && data.y === down.y), 'Missing corresponding real mouse up');
  }
  results.push({view, session: [...sessionIds][0], slot, nativeRegions: slotFrames.length,
    nodes: nodes.size, records: records.length, realMouse: flags.includes('--mouse')});
}
console.log(JSON.stringify({passed: true, results}, null, 2));
