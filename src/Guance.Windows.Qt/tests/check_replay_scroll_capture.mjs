import fs from 'node:fs';
import assert from 'node:assert/strict';

// Acceptance budgets for this fixture, not a claim of video-rate recording.
const maxGapMs = 200;
const endTolerancePx = 3;
const timeToleranceMs = 100;

function nativeScrollSeries(records, contentHeight) {
  const frames = new Map();
  let initialized = false;
  let baselineY;
  const series = [];
  for (const record of records) {
    if (record.type === 10) {
      frames.clear();
      for (const frame of record.data?.wireframes || []) {
        assert(!frames.has(frame.id), 'Duplicate full-snapshot node ID');
        frames.set(frame.id, frame);
      }
      initialized = true;
    } else if (record.type === 11 && record.data?.source === 0 && initialized) {
      for (const remove of record.data.removes || []) frames.delete(remove.id);
      for (const update of record.data.updates || []) {
        assert(frames.has(update.id), 'Mutation update has no baseline node');
        frames.set(update.id, {...frames.get(update.id), ...update});
      }
      for (const add of record.data.adds || []) {
        assert(!frames.has(add.wireframe.id), 'Mutation adds a duplicate node');
        frames.set(add.wireframe.id, add.wireframe);
      }
    } else continue;
    const frame = [...frames.values()].find(f => f.type === 'shape' && Math.abs(f.height - contentHeight) <= 1);
    if (!frame) continue;
    baselineY ??= frame.y;
    series.push({timestamp: record.timestamp, y: baselineY - frame.y});
  }
  return series;
}

function checkMotion(actual, replay) {
  assert(actual.length >= 8, 'Missing actual continuous scroll samples');
  assert(actual.every(p => p.contentHeight > p.viewportHeight * 3), 'Content must exceed three viewports');
  assert(replay.length > 0, 'No replay positions');
  const bursts = [];
  for (const p of actual) {
    let burst = bursts.at(-1);
    if (!burst || p.timestamp - burst.at(-1).timestamp > 250) bursts.push(burst = []);
    burst.push(p);
  }
  const motions = bursts.filter(b => b.length >= 5 && b.at(-1).timestamp - b[0].timestamp >= 300
    && Math.abs(b.at(-1).y - b[0].y) > 30);
  assert(motions.some(b => b.at(-1).y > b[0].y), 'Missing continuous downward operation');
  assert(motions.some(b => b.at(-1).y < b[0].y), 'Missing continuous upward operation');
  return motions.map(b => {
    const start = b[0].timestamp;
    const end = b.at(-1).timestamp;
    const before = replay.filter(p => p.timestamp <= start).at(-1);
    const during = replay.filter(p => p.timestamp > start && p.timestamp <= end + maxGapMs);
    const points = [...(before ? [before] : []), ...during];
    const changed = points.filter((p, i) => i === 0 || Math.abs(p.y - points[i - 1].y) >= 1);
    const times = [start, ...during.filter(p => p.timestamp < end).map(p => p.timestamp), end];
    const largestGapMs = Math.max(...times.slice(1).map((t, i) => t - times[i]));
    const endpoint = points.at(-1);
    const endErrorPx = endpoint ? Math.abs(endpoint.y - b.at(-1).y) : null;
    const pathTolerancePx = Math.max(8, b[0].viewportHeight * 0.03);
    const expectedAt = timestamp => {
      const next = b.findIndex(p => p.timestamp >= timestamp);
      if (next < 0) return b.at(-1).y;
      if (next === 0) return b[0].y;
      const left = b[next - 1], right = b[next];
      const ratio = (timestamp - left.timestamp) / Math.max(1, right.timestamp - left.timestamp);
      return left.y + (right.y - left.y) * ratio;
    };
    // Slow integer-valued scrollbars can remain at the same pixel for >200 ms.
    // Do not demand fabricated duplicate frames while the actual UI is within
    // the existing endpoint tolerance. Keep the raw gap for auditability.
    const largestMotionGapMs = Math.max(0, ...times.slice(1).map((right, i) => {
      const left = times[i];
      const actualPositions = [expectedAt(left), expectedAt(right),
        ...b.filter(p => p.timestamp >= left && p.timestamp <= right).map(p => p.y)];
      return Math.max(...actualPositions) - Math.min(...actualPositions) > endTolerancePx ? right - left : 0;
    }));
    const rawMaxPathErrorPx = during.length
      ? Math.max(...during.map(p => Math.abs(p.y - expectedAt(p.timestamp)))) : null;
    // Browser scroll timestamps can precede the fixture's scroll callback by
    // one sample interval. Compare a bounded time window, not an arbitrary
    // matching offset elsewhere in the run.
    const maxPathErrorPx = during.length ? Math.max(...during.map(p => {
      const left = expectedAt(p.timestamp - timeToleranceMs);
      const right = expectedAt(p.timestamp + timeToleranceMs);
      return Math.max(0, Math.min(left, right) - p.y, p.y - Math.max(left, right));
    })) : null;
    // Also catch reversing/overshooting while the real operation is monotonic.
    const direction = Math.sign(b.at(-1).y - b[0].y);
    const followsDirection = changed.slice(1).every((p, i) => (p.y - changed[i].y) * direction >= -endTolerancePx);
    return {start, end, durationMs: end - start, actualSamples: b.length,
      replayChangedPositions: changed.length, largestGapMs, largestMotionGapMs, endErrorPx, rawMaxPathErrorPx, maxPathErrorPx, pathTolerancePx, followsDirection,
      pass: changed.length >= 3 && largestMotionGapMs <= maxGapMs
        && endErrorPx !== null && endErrorPx <= endTolerancePx && followsDirection
        && maxPathErrorPx !== null && maxPathErrorPx <= pathTolerancePx};
  });
}

if (process.argv.includes('--self-test')) {
  const actual = [1, -1].flatMap((direction, phase) => Array.from({length: 61}, (_, i) => ({
    timestamp: 1000 + phase * 3000 + i * 20, y: direction > 0 ? i * 10 : 600 - i * 10,
    contentHeight: 4000, viewportHeight: 500})));
  const smooth = [{timestamp: 900, y: 0}, ...actual.filter((_, i) => i % 5 === 0), actual.at(-1)];
  assert(checkMotion(actual, smooth).every(b => b.pass));
  assert(checkMotion(actual, [{timestamp: 900,y:0},{timestamp:2300,y:600},{timestamp:5300,y:0}]).every(b => !b.pass));
  assert(checkMotion(actual, [{timestamp:900,y:0},{timestamp:3000,y:600},{timestamp:6000,y:0}]).every(b => !b.pass));
  assert.throws(() => checkMotion(actual.slice(0, 61), smooth), /upward/);
  assert.throws(() => checkMotion(actual.map(p => ({...p, contentHeight: 501})), smooth), /three/);
  assert(checkMotion(actual, smooth.map(p => ({...p,y:p.y > 0 ? 600 : 0}))).every(b => !b.pass));
  const full = {type:10,timestamp:900,data:{wireframes:[{id:1,type:'shape',height:4000,y:10}]}};
  const delta = {type:11,timestamp:1000,data:{source:0,updates:[{id:1,y:-90}],adds:[],removes:[]}};
  assert.deepEqual(nativeScrollSeries([full,delta],4000), [{timestamp:900,y:0},{timestamp:1000,y:100}]);
  assert.deepEqual(nativeScrollSeries([delta],4000), []);
  assert.throws(() => nativeScrollSeries([full,{...delta,data:{...delta.data,updates:[{id:2,y:0}]}}],4000), /baseline/);
  const readded = {type:11,timestamp:1100,data:{source:0,removes:[{id:1}],adds:[{wireframe:{id:2,type:'shape',height:4000,y:10}}]}};
  assert.equal(nativeScrollSeries([full,delta,readded],4000).at(-1).y,0);
  const incrementalMotion = [full, ...smooth.slice(1).map(p=>({type:11,timestamp:p.timestamp,
    data:{source:0,updates:[{id:1,y:10-p.y}],adds:[],removes:[]}}))];
  assert(checkMotion(actual,nativeScrollSeries(incrementalMotion,4000)).every(b=>b.pass));
  assert(checkMotion(actual,nativeScrollSeries([full,
    {type:11,timestamp:2300,data:{source:0,updates:[{id:1,y:-590}]}},
    {type:11,timestamp:5300,data:{source:0,updates:[{id:1,y:10}]}}],4000)).every(b=>!b.pass));
  const slowActual = actual.map(p=>({...p,timestamp:p.timestamp+(p.timestamp>=1020?220:0)}));
  slowActual[0].y=1; slowActual[1].y=2;
  const exactSlow=[{timestamp:900,y:0},...slowActual];
  const slowResult=checkMotion(slowActual,exactSlow);
  assert(slowResult.every(b=>b.pass));
  assert(slowResult.some(b=>b.largestGapMs>maxGapMs && b.largestMotionGapMs<=maxGapMs));
  assert(checkMotion(slowActual,[{timestamp:900,y:0},{timestamp:2600,y:600},{timestamp:5600,y:0}]).every(b=>!b.pass));
  console.log(JSON.stringify({selfTests: 15, pass: true}));
  process.exit(0);
}

const [capturePath, metricsPath] = process.argv.slice(2);
assert(capturePath && metricsPath, 'Usage: node check_replay_scroll_capture.mjs <capture.json> <metrics.json> [--kind widgets|qml|web]');
const kindAt = process.argv.indexOf('--kind');
const kinds = kindAt < 0 ? ['widgets', 'qml', 'web'] : [process.argv[kindAt + 1]];
assert(kinds.every(k => ['widgets','qml','web'].includes(k)), 'Invalid kind');
const capture = JSON.parse(fs.readFileSync(capturePath, 'utf8').replace(/^\uFEFF/, ''));
const metrics = JSON.parse(fs.readFileSync(metricsPath, 'utf8').replace(/^\uFEFF/, ''));
const views = new Map();
for (const request of capture) {
  if (!request.segment) continue;
  const id = request.fields?.view_id;
  if (!views.has(id)) views.set(id, []);
  views.get(id).push(...request.segment.records);
}
for (const [id, records] of views) {
  const unique = new Map(records.map(r => [JSON.stringify(r), r]));
  views.set(id, [...unique.values()].sort((a,b) => a.timestamp - b.timestamp));
}
const results = [];
for (const kind of kinds) {
  try {
    const actual = metrics[kind + 'Scroll'];
    assert(Array.isArray(actual) && actual.length, `Missing ${kind} metrics`);
    const candidates = [];
    for (const [viewId, records] of views) {
      if (kind === 'web') {
        if (!records.some(r => r.type === 2)) continue;
        const scrolls = records.filter(r => r.type === 3 && r.data?.source === 3);
        const ids = new Set(scrolls.map(r => r.data.id));
        for (const id of ids) {
          const series = scrolls.filter(r => r.data.id === id).map(r => ({timestamp:r.timestamp,y:r.data.y}));
          // The fixture scrolls the document; its range exceeds one viewport.
          if (Math.max(...series.map(p=>p.y)) > actual[0].viewportHeight) candidates.push({viewId, series});
        }
      } else {
        if (!records.some(r => r.type === 4 && r.data?.href === 'qt_' + kind)) continue;
        const series = nativeScrollSeries(records,actual[0].contentHeight);
        if (!series.length) continue;
        assert(series[0].timestamp < actual[0].timestamp, 'Missing pre-scroll baseline');
        candidates.push({viewId, series});
      }
    }
    assert.equal(candidates.length, 1, 'Expected one unambiguous long-page View');
    const {viewId, series} = candidates[0];
    const bursts = checkMotion(actual, series);
    results.push({kind, viewId, actualSamples:actual.length, replayPositions:series.length,
      bursts, pass:bursts.every(b=>b.pass)});
  } catch (error) {
    results.push({kind,pass:false,error:error.message});
  }
}
const report = {run:metrics.run, budgets:{maxGapMs,endTolerancePx,timeToleranceMs}, results,
  pass:results.every(r=>r.pass), onlineVisualVerified:false};
console.log(JSON.stringify(report, null, 2));
process.exitCode = report.pass ? 0 : 1;
