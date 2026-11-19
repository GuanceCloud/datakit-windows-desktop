// Render captured wireframes with the actual Web Console node/style converters.
// No SDK connection, HTTP upload, npm install, or browser service is required.
import fs from 'node:fs';
import path from 'node:path';
import { stripTypeScriptTypes } from 'node:module';
import { createHash } from 'node:crypto';

const args = process.argv.slice(2);
const pairMode = args[0] === '--pair';
if (pairMode) args.shift();
const runtimeMode = args[0] === '--runtime';
const [beforeDir, afterDir] = args;
const frontendRoot = runtimeMode ? args[1] : args[2];
const destination = runtimeMode ? args[2] : args[3];
if (!destination) throw new Error('Usage: node render_control_coverage.mjs <before> <after> <webclient-root> <report.html>');
const sourceDir = path.join(frontendRoot, 'src/business/Rum/SessionReplay/MobileSessionReplay');
const styleSource = fs.readFileSync(path.join(sourceDir, 'generalStyle.ts'), 'utf8');
const nodeSource = fs.readFileSync(path.join(sourceDir, 'generalNode.ts'), 'utf8');
const moduleUrl = source => `data:text/javascript;base64,${Buffer.from(source).toString('base64')}`;
const styleUrl = moduleUrl(stripTypeScriptTypes(styleSource));
const nodeCode = stripTypeScriptTypes(nodeSource).replace(/^import[\s\S]*?from\s+['"][^'"]+['"];?\s*/gm, '');
const converters = await import(moduleUrl(`
import { generateShapeWireframeStyle, generateTextRectStyle, generateTextStyle, generatePlaceholderStyle, styleToString } from '${styleUrl}';
const NodeType = { Document: 0, DocumentType: 1, Element: 2, Text: 3, CDATA: 4, Comment: 5 };
${nodeCode}`));
if (runtimeMode) {
  const plainStyle = stripTypeScriptTypes(styleSource).replace(/^export\s+/gm, '');
  const plainNodes = nodeCode.replace(/^export\s+/gm, '');
  const code = `const NodeType={Document:0,DocumentType:1,Element:2,Text:3,CDATA:4,Comment:5};\n${plainStyle}\n${plainNodes}\n
function createNode(n){if(n.type===3)return document.createTextNode(n.textContent||'');const e=n.isSVG?document.createElementNS('http://www.w3.org/2000/svg',n.tagName):document.createElement(n.tagName);for(const[k,v]of Object.entries(n.attributes||{}))e.setAttribute(k,String(v));for(const c of n.childNodes||[])e.append(createNode(c));return e}
window.renderScene=scene=>{const root=document.querySelector('#scene');while(root.firstChild)root.removeChild(root.firstChild);root.style.width=scene.width+'px';root.style.height=scene.height+'px';const view='manual';generalInstance(view);scene.wireframes.forEach((f,i)=>{const make=f.type==='text'?generateTextNode:f.type==='image'?generalImageNode:f.type==='placeholder'?generatePlaceholderNode:f.type==='webview'?generalWebViewNode:generalShapeNode;root.append(createNode(make(view,f,i,'coverage')))});clearCacheByViewId(view);return scene.wireframes.length};`;
  fs.mkdirSync(path.dirname(destination), { recursive: true });
  fs.writeFileSync(destination, `<!doctype html><html><meta charset="utf-8"><style>body{margin:0;background:#e9edf3}#scene{position:relative;overflow:hidden;isolation:isolate;background:white}#scene>div{left:0;top:0}</style><div id="scene"></div><script>${code.replaceAll('</script', '<\\/script')}</script></html>`);
  console.log(JSON.stringify({ runtime: path.resolve(destination) }));
  process.exit(0);
}
const before = JSON.parse(fs.readFileSync(path.join(beforeDir, 'manifest.json'), 'utf8'));
const after = JSON.parse(fs.readFileSync(path.join(afterDir, 'manifest.json'), 'utf8'));
const escape = value => String(value ?? '').replaceAll('&', '&amp;').replaceAll('<', '&lt;').replaceAll('>', '&gt;').replaceAll('"', '&quot;');
function html(node) {
  if (node.type === 3) return escape(node.textContent);
  const attrs = Object.entries(node.attributes ?? {}).map(([key, value]) => ` ${escape(key)}="${escape(value)}"`).join('');
  return `<${node.tagName}${attrs}>${(node.childNodes ?? []).map(html).join('')}</${node.tagName}>`;
}
function replay(directory, test) {
  if (!test?.stem) return '<p>Fixture unavailable</p>';
  const scene = JSON.parse(fs.readFileSync(path.join(directory, test.stem + '.json'), 'utf8'));
  converters.generalInstance(test.stem);
  const contents = scene.wireframes.map((frame, index) => {
    const make = frame.type === 'text' ? converters.generateTextNode : frame.type === 'image' ? converters.generalImageNode
      : frame.type === 'placeholder' ? converters.generatePlaceholderNode : frame.type === 'webview' ? converters.generalWebViewNode : converters.generalShapeNode;
    return html(make(test.stem, frame, index, 'coverage'));
  }).join('');
  converters.clearCacheByViewId(test.stem);
  const scale = Math.min(380 / scene.width, 220 / scene.height);
  return `<div style="width:380px;height:220px;overflow:hidden"><div class="scene" style="width:${scene.width}px;height:${scene.height}px;transform:scale(${scale});transform-origin:top left">${contents}</div></div>`;
}
const known = {
  'QGraphicsView': '仍待专门适配：Graphics Scene / 自绘内容。',
  'QLabel-rich': '转为纯文本；粗体、斜体和行内样式仍有差异。',
  'QTextEdit': '正文可见；富文本样式与长文档视口排版仍需专项。',
  'QTextBrowser': '正文可见；HTML/CSS 格式仍需专项。',
  'QDial': '保留数值位置的语义表达；主题刻度与外观仍有差异。',
  'Dial': '保留数值位置的语义表达；主题刻度、渐变和外观仍有差异。',
  'QLCDNumber': '数值与显示尺寸已恢复；七段数字外观及 display(QString) 特殊字符仍需专项。',
  'Text-rich': '已转为可读正文；粗体、斜体等行内样式仍有差异。',
  'Canvas': '允许文字及图片时对照画布图像；遮罩状态应显示占位。',
  'BusyIndicator': '动画外观仍需专项。',
  'Menu': '本轮覆盖 Popup.Item 内嵌菜单；独立原生 Popup 窗口尚需专项。',
  'QProgressBar': '进度内容和位置已映射；Windows 原生主题的绿色填充与调色板语义色可能不同。',
  'ProgressBar': '进度位置已映射；原生主题填充色与调色板语义色仍可能不同。',
  'QTableView': '表头和单元格正文已恢复；原生主题与调色板背景仍有差异。',
  'QTableWidget': '表头和单元格正文已恢复；自定义委托和主题背景仍需专项。',
  'DelayButton': '按钮文字可见；按住进度环仍需专门映射。',
  'Slider': '已按实际子控件枚举映射轨道与滑块；主题填充和刻度仍有差异。',
  'ScrollBar': '滑块位置已映射；原生主题的轨道、颜色仍有差异。',
};
const fixNotes = {
  'QCheckBox': '复选标记已恢复；保留独立的选中、未选中和部分选中状态。',
  'QCheckBox-partial': '部分选中标记已恢复。',
  'QRadioButton': '已恢复圆形单选标记。',
  'QLineEdit-password': '修复前 Allow 文本策略会输出原始密码；当前匹配实际控件显示内容。此处全部为合成测试数据。',
  'ListView': '已修复委托的可视父级隐私继承；此公开样例按 Allow 策略显示正文，MaskAll 仍遮罩。',
  'GridView': '已修复委托的可视父级隐私继承。',
  'Tumbler': '已修复委托的可视父级隐私继承。',
};
let lastCategory = '';
const orderedCases = [...after.cases].sort((a,b) => (a.category || '').localeCompare(b.category || '') || a.family.localeCompare(b.family) || a.id.localeCompare(b.id));
const rows = orderedCases.map(test => {
  const previous = before.cases.find(item => item.id === test.id && item.family === test.family);
  const missing = test.missingText?.length ?? 0;
  const pngPath = test.stem && path.join(afterDir, test.stem + '.png');
  const original = pngPath && fs.existsSync(pngPath) ? `<img width="380" height="220" style="object-position:top left" src="data:image/png;base64,${fs.readFileSync(pngPath).toString('base64')}">` : '<p>无截图</p>';
  const note = test.error || known[test.id] || fixNotes[test.id] || (missing ? `缺少正文：${test.missingText.join(', ')}` : '检查正文、状态、边框、裁剪和主题差异；文字标记通过不代表像素一致。');
  const changed = previous?.stem && test.stem && fs.readFileSync(path.join(beforeDir, previous.stem + '.json'), 'utf8') !== fs.readFileSync(path.join(afterDir, test.stem + '.json'), 'utf8');
  const category = test.category || '控件对照';
  const heading = category !== lastCategory ? `<h2 class="category" data-category="${escape(category)}">${escape(category)}</h2>` : '';
  lastCategory = category;
  return `${heading}<article id="${escape(test.stem)}" data-category="${escape(category)}" data-name="${escape(test.family + ' ' + test.id)}" data-changed="${changed}" data-issue="${missing > 0 || !!known[test.id]}"><h2>${escape(test.family)} / ${escape(test.id)} <small>${pairMode ? '新增样例' : changed ? '映射已变更' : '映射未变更'}</small></h2><p>${escape(note)}</p><p>正文标记缺失 ${missing}；图元 ${test.frames ?? 0}</p><div class="compare"><section><h3>原始 Qt 控件（合成数据）</h3>${original}</section>${pairMode ? '' : `<section><h3>历史基线 / Web Console 转换器</h3>${replay(beforeDir, previous)}</section>`}<section><h3>当前 / Web Console 转换器</h3>${replay(afterDir, test)}</section></div></article>`;
}).join('\n');
const fingerprint = createHash('sha256').update(styleSource).update(nodeSource).digest('hex');
fs.mkdirSync(path.dirname(destination), { recursive: true });
fs.writeFileSync(destination, `<!doctype html><html lang="zh-CN"><meta charset="utf-8"><title>Qt 控件显示对照</title><style>
body{font:14px system-ui;margin:24px;background:#f4f6f9;color:#192436}header{position:sticky;top:0;background:#f4f6f9;padding:12px 0;z-index:9999}h1{font-size:24px;margin:0 0 8px}h2{font-size:18px}h3{font-size:13px;color:#53627a}small{font-size:12px;color:#53627a}input,select{padding:8px;border:1px solid #bbc7d8;border-radius:6px;margin-right:12px}article{background:white;border:1px solid #d8e0eb;border-radius:10px;margin:16px 0;padding:16px;overflow:auto}.compare{display:flex;gap:18px}.compare section{flex:0 0 380px}.scene{position:relative;overflow:hidden;background:white;isolation:isolate}.scene>div{left:0;top:0}section>img{object-fit:contain}p{line-height:1.6}.meta{font-size:12px;overflow-wrap:anywhere}
</style><header><h1>Qt ${escape(after.qtVersion)} 控件显示对照 · ${after.cases.length} 项</h1><p>真实 Windows Qt 合成控件截图，与本地 Web Console 源码转换结果并排比较。离线静态呈现，不代表线上时间线实播验收。当前转换器将文字字号减 2px，字体差异适用于所有文字控件。</p><input id="search" placeholder="搜索控件名称" aria-label="搜索控件名称"><select id="filter"><option value="all">全部控件</option><option value="changed">映射有变更</option><option value="issue">已知差异 / 待适配</option></select><span id="count"></span></header>${rows}<p class="meta">转换器 SHA256：${fingerprint}</p><script>
const articles=[...document.querySelectorAll('article')];function filter(){const q=document.querySelector('#search').value.toLowerCase(),f=document.querySelector('#filter').value;let count=0;for(const a of articles){const show=(a.dataset.name+' '+a.dataset.category).toLowerCase().includes(q)&&(f==='all'||f==='changed'&&a.dataset.changed==='true'||f==='issue'&&a.dataset.issue==='true');a.hidden=!show;if(show)count++}for(const h of document.querySelectorAll('.category'))h.hidden=!articles.some(a=>!a.hidden&&a.dataset.category===h.dataset.category);document.querySelector('#count').textContent=count+' 项'}document.querySelector('#search').addEventListener('input',filter);document.querySelector('#filter').addEventListener('change',filter);filter();</script></html>`);
console.log(JSON.stringify({ report: path.resolve(destination), cases: after.cases.length, rendererSha256: fingerprint }));
