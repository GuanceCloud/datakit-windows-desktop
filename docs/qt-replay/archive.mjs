// Freeze a Qt control review and the evidence referenced by its published outputs.
import fs from 'node:fs';
import path from 'node:path';
import { createHash } from 'node:crypto';
import { fileURLToPath } from 'node:url';

const archive = path.dirname(fileURLToPath(import.meta.url));
const [date, input = path.join(archive, 'index.html'), savedEdition] = process.argv.slice(2);
if (!/^\d{4}-\d{2}-\d{2}(?:\.\d+)?$/.test(date) || !input || !/^(?:index|visual-review-\d{8})\.html$/.test(path.basename(input))) {
  throw new Error('Usage: node archive.mjs YYYY-MM-DD[.N] [path/to/report.html] [saved-edition-directory]');
}
const repository = path.resolve(archive, '../..');
const edition = path.join(archive, 'history', date);
const source = path.resolve(input);
const working = path.dirname(source);
const stem = path.basename(input, '.html');
const portable = stem === 'index';
const inventory = portable ? 'inventory.csv' : stem.replace(/^visual-review-/, 'control-inventory-') + '.csv';
const reports = new Map([
  [source, 'index.html'],
  [path.join(working, portable ? 'report.md' : stem + '.md'), 'report.md'],
  [path.join(working, portable ? 'report.json' : stem + '.json'), 'report.json'],
  [path.join(working, portable ? 'records.csv' : stem + '.csv'), 'records.csv'],
  [path.join(working, inventory), 'inventory.csv']
]);
if (fs.existsSync(edition)) throw new Error('Edition already exists: ' + date);
fs.mkdirSync(path.dirname(edition), { recursive: true });
const temporary = fs.mkdtempSync(path.join(path.dirname(edition), '.import-'));
const destinations = new Map();
const owners = new Map();
const slash = filename => filename.split(path.sep).join('/');

function publish(filename) {
  if (destinations.has(filename)) return destinations.get(filename);
  const relative = path.relative(repository, filename);
  if (relative === '..' || relative.startsWith('..' + path.sep) || path.isAbsolute(relative)) {
    throw new Error('Evidence outside repository: ' + filename);
  }
  const readFrom = savedEdition && reports.has(filename)
    ? path.join(path.resolve(savedEdition), path.basename(filename)) : filename;
  const bytes = fs.readFileSync(readFrom);
  const extension = path.extname(filename);
  const document = reports.has(filename) || ['.html', '.md'].includes(extension);
  if (!document) {
    const digest = createHash('sha256').update(bytes).digest('hex');
    // Keep evidence immutable across runs, including when a fixture reuses a filename.
    const fileType = extension === '.cmd' ? '.cmd.txt' : extension;
    const target = path.join(archive, 'evidence', digest.slice(0,2), digest + fileType);
    fs.mkdirSync(path.dirname(target), { recursive: true });
    try {
      fs.writeFileSync(target, bytes, { flag: 'wx' });
    } catch (error) {
      if (error.code !== 'EEXIST' || !fs.readFileSync(target).equals(bytes)) throw error;
    }
    destinations.set(filename, target);
    return target;
  }

  const supportName = portable && path.dirname(filename) === path.join(working, 'support')
    ? path.basename(filename) : path.basename(path.dirname(filename)) + '-' + path.basename(filename);
  const name = reports.get(filename) ?? path.join('support', supportName);
  const target = path.join(edition, name);
  if (owners.has(target)) throw new Error('Duplicate document destination: ' + name);
  owners.set(target, filename);
  destinations.set(filename, target);
  function link(url) {
    if (!url || /^(?:#|\/\/|[a-z][a-z\d+.-]*:)/i.test(url)) return url;
    const [, pathname, suffix] = /^([^?#]*)(.*)$/.exec(url);
    const linked = path.resolve(path.dirname(filename), decodeURIComponent(pathname));
    return slash(path.relative(path.dirname(target), publish(linked))) + suffix;
  }
  let content = bytes.toString('utf8');
  if (extension === '.html') {
    // A saved WebEngine page also contains recorder JavaScript and serialized DOM.
    // Rewrite real markup attributes only, leaving scripts, styles and comments intact.
    content = content.replace(/<script\b[^>]*>[\s\S]*?<\/script>|<style\b[^>]*>[\s\S]*?<\/style>|<!--[\s\S]*?-->|<[a-z][^>]*>/gi, tag => {
      if (/^<(?:script\b|style\b|!)/i.test(tag)) return tag;
      return tag.replace(/(\s(?:href|src)=)(["'])(.*?)\2/gi, (_, attr, quote, url) => attr + quote + link(url) + quote);
    });
  } else if (extension === '.md') {
    content = content.replace(/\[启动 (Qt [56]) 人工回归画廊\]\(/g, '[$1 原验收机启动脚本](')
      .replace(/\]\(([^)\s]+)\)/g, (_, url) => '](' + link(url) + ')');
  } else {
    // The JSON and CSV exports store paths relative to the original report.
    const assetPath = /^(?![a-z][a-z\d+.-]*:|[\\/])[^\s]+\.(?:png|jpe?g|webp|json|html|csv|md|log)$/i;
    if (extension === '.json') {
      content = JSON.stringify(JSON.parse(content, (_, value) =>
        typeof value === 'string' && assetPath.test(value) ? link(value) : value), null, 2);
    } else {
      content = content.replace(/"([^"\r\n]+)"/g, (cell, value) => assetPath.test(value) ? '"' + link(value) + '"' : cell);
    }
  }
  const output = path.join(temporary, name);
  fs.mkdirSync(path.dirname(output), { recursive: true });
  fs.writeFileSync(output, content);
  return target;
}

try {
  for (const filename of reports.keys()) publish(filename);
  fs.renameSync(temporary, edition);
  console.log('Archived ' + date + ' (' + destinations.size + ' source files).');
} finally {
  if (path.dirname(temporary) === path.dirname(edition) && path.basename(temporary).startsWith('.import-') && fs.existsSync(temporary)) {
    fs.rmSync(temporary, { recursive: true });
  }
}
