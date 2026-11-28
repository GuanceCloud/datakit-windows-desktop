import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { inflateSync } from 'node:zlib';

const [exe, output] = process.argv.slice(2);
if (!output) throw Error('Usage: node record.mjs privacy_capture.exe output-directory');
for (const family of ['widgets', 'qml']) {
  const dir = path.join(output, family);
  fs.mkdirSync(dir, {recursive: true});
  const pointers = [];
  const server = http.createServer(async (req, res) => {
    try {
      const chunks = [];
      for await (const chunk of req) chunks.push(chunk);
      const type = req.headers['content-type'] ?? '';
      if (type.startsWith('multipart/form-data')) {
        const form = await new Response(Buffer.concat(chunks), {headers: {'Content-Type': type}}).formData();
        const compressed = await form.get('segment').arrayBuffer();
        const segment = JSON.parse(inflateSync(Buffer.from(compressed)));
        pointers.push(...segment.records.filter(r => r.type === 11 && r.data?.source === 9));
      }
      res.end('{}');
    } catch (error) {
      console.error(error.message);
      res.writeHead(500).end();
      process.exitCode = 1;
    }
  });
  await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
  try {
    const child = spawn(exe, [family, path.resolve(dir), String(server.address().port)], {stdio:'inherit', windowsHide:true});
    const code = await new Promise((resolve, reject) => { child.once('error', reject); child.once('exit', resolve); });
    assert.equal(code, 0, family + ' capture failed');
    const capture = JSON.parse(fs.readFileSync(path.join(dir, 'capture.json')));
    for (const entry of capture.cases.filter(e => e.clickStart)) {
      entry.pointerRecords = pointers.filter(r => r.timestamp >= entry.clickStart && r.timestamp <= entry.clickEnd);
      const expectPointer = entry.value !== 'hide' && entry.value !== 'true';
      assert.deepEqual(entry.pointerRecords.map(r => r.data.pointerEventType), expectPointer ? ['down','up'] : [], family + '/' + entry.group + '/' + entry.value);
      for (const {data} of entry.pointerRecords) assert.deepEqual([data.x, data.y], [80,112]);
    }
    fs.writeFileSync(path.join(dir, 'verified.json'), JSON.stringify(capture));
    console.log(capture.qtVersion, family, capture.cases.length, 'captures verified');
  } finally {
    await new Promise(resolve => server.close(resolve));
  }
}
