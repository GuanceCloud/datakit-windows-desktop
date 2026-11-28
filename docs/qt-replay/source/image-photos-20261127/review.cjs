const fs = require('node:fs');
const path = require('node:path');
const { createHash } = require('node:crypto');

const directory = 'source/' + path.basename(__dirname);
const title = 'Image 真实照片专项 · 2026-11-27';
const scope = 'QtAcceptance 的两个 QML 入口均使用允许图片的隐私设置。左侧通过 file URL 读取火箭发射 JPEG，右侧通过 HTTPS 加载宇航员肖像 PNG。将远端地址改为拒绝连接的本机 HTTP 地址后，检查左图能否继续显示。';
const result = '两个版本的两个入口均通过照片内容检查。加载成功时，Qt 原图与本地回放里均可辨认左侧火箭和右侧宇航员。远端请求失败时，右侧为空，左侧火箭仍可见。';
const limitations = '控件目录另有两项文字显示差异。Qt 5 的状态文字在回放中有重影。Qt 6 的状态文字为白色，在本轮目录的白色背景上不可见，采集 JSON 中仍能读到 Ready 或 Failed。独立 Qt Quick 窗口的状态文字可辨认。';
const method = '配对图左栏为同次 Qt 窗口截图，右栏为 Web Console 转换器在本地渲染 SDK 采集 JSON 的结果，两栏截取相同的照片区域。验收范围为本地采集与静态回放。';
const heading = 'Qt 版本 | 入口 | 两张照片加载成功 | 远端失败、本地仍可见';

function capture(kit, version, entry, outcome) {
    const stem = kit + '-' + outcome + '-' + entry;
    const scene = JSON.parse(fs.readFileSync(path.join(__dirname, stem + '.json'), 'utf8'));
    const expected = outcome === 'ready' ? 'Ready' : 'Failed';
    const labels = scene.wireframes.filter(frame => frame.type === 'text').map(frame => frame.text);
    const log = fs.readFileSync(path.join(__dirname, kit + '-' + outcome + '.log'), 'utf8');
    if (scene.qtVersion !== version || scene.localSourceScheme !== 'file' || scene.localStatus !== 1 ||
        scene.remoteStatus !== (outcome === 'ready' ? 1 : 3) ||
        new URL(scene.remoteUrl).protocol !== (outcome === 'ready' ? 'https:' : 'http:') ||
        !labels.includes('Local file · Ready') || !labels.includes('Remote URL · ' + expected) ||
        !log.includes('PHOTO PASS Qt=' + version + ' local=1 remote=' + scene.remoteStatus)) {
        throw new Error('照片验收记录与采集状态不一致 ' + stem);
    }
    const pair = stem + '-pair.png';
    const original = stem + '-qt.png';
    const sha256 = filename => createHash('sha256').update(fs.readFileSync(path.join(__dirname,filename))).digest('hex');
    return {
        outcome, localStatus: 'Ready', remoteStatus: expected, remoteUrl: scene.remoteUrl,
        original: directory + '/' + original, originalSha256: sha256(original),
        comparison: directory + '/' + pair, comparisonSha256: sha256(pair),
        scene: directory + '/' + stem + '.json', sceneSha256: sha256(stem + '.json'),
        log: directory + '/' + kit + '-' + outcome + '.log'
    };
}

const entries = [];
for (const [kit, version] of [['qt5', '5.15.2'], ['qt6', '6.8.3']]) {
    for (const [entry, name] of [['catalog', '控件目录 · Image-photos'], ['window', '独立 Qt Quick 窗口']]) {
        const runs = ['ready', 'failed'].map(outcome => capture(kit, version, entry, outcome));
        entries.push({kit, version, entry, name, runs});
    }
}
function htmlLinks(run) {
    return `<a href="${run.comparison}">查看对照图</a> · <a href="${run.scene}">采集 JSON</a> · <a href="${run.log}">运行日志</a>`;
}
function mdLinks(run) {
    return `[对照图](${run.comparison}) · [采集 JSON](${run.scene}) · [日志](${run.log})`;
}
const table = entries.map(entry =>
    `<tr><th>${entry.version}</th><td>${entry.name}</td>${entry.runs.map(run => '<td>'+htmlLinks(run)+'</td>').join('')}</tr>`
).join('\n');
const example = entries.find(entry => entry.kit === 'qt6' && entry.entry === 'window');
const figures = example.runs.map((run, index) =>
    `<figure><figcaption>${index === 0 ? '本地与远端照片加载成功' : '远端加载失败，本地火箭仍可见'}</figcaption><a href="${run.comparison}"><img width="100%" src="${run.comparison}" alt="Qt 6 独立窗口原图与回放对照"></a></figure>`
).join('');
const html = `<section id="image-photos"><h2>${title}</h2><p>${scope}</p><p>${result}</p><div class="pair">${figures}</div><p>${method}</p><table><thead><tr>${heading.split(' | ').map(cell=>'<th>'+cell+'</th>').join('')}</tr></thead><tbody>${table}</tbody></table><p>${limitations}</p></section>`;
const rows = entries.map(entry => '| ' + [entry.version, entry.name, ...entry.runs.map(mdLinks)].join(' | ') + ' |');
const markdown = ['## ' + title, scope, result, method, ['| '+heading+' |','|---|---|---|---|',...rows].join('\n'), limitations].join('\n\n');
module.exports = { entries, html, markdown };
