const fs = require('node:fs');
const path = require('node:path');
const root = path.resolve(__dirname, '../..');
const date = '2026-11-28';
const gallery = 'support/privacy-mask.html';
const qmlValues = {
  text:{allow:'Allow',maskSensitiveInputs:'MaskSensitiveInputs',maskAllInputs:'MaskAllInputs',maskAll:'MaskAll'},
  image:{maskNone:'AllowImages',maskLargeOnly:'MaskLargeImages',maskAll:'MaskImages'},
  touch:{show:'ShowTouches',hide:'HideTouches'}
};
const groups = {
  text: ['文本', '比较标题 Travel card、普通输入 Oslo-42、密码框和按钮 Confirm。两种输入遮盖策略在本例中产生相同画面。', {
    allow:'保留标题、普通输入和按钮文字，密码框仍显示遮盖字符。',
    maskSensitiveInputs:'普通输入和密码均被遮盖，标题和按钮文字可见。',
    maskAllInputs:'普通输入和密码均被遮盖，标题和按钮文字可见。',
    maskAll:'标题、普通输入、密码和按钮文字全部遮盖。'}],
  singleInput: ['指定单个输入框打码', '两个同级普通输入框共用允许文本的父容器。仅给下方 Masked input 设置 MaskAllInputs，上方 Public input 继承父级设置。两张 Qt 原图均使用合成内容。', {
    initial:'上方显示 Oslo-42，下方在回放中显示 8 个星号。',
    edited:'用键盘将上方改为 2048、下方改为 763。回放显示 2048 和 3 个星号，两次快照均未记录下方原文。'}],
  image: ['图片', '同一图案分别显示为 40 × 40 和 112 × 112。保留默认大图阈值 100。', {
    maskNone:'两张图均显示山和太阳。', maskLargeOnly:'40 × 40 小图可见，112 × 112 大图显示 Image 占位。',
    maskAll:'两张图均显示 Image 占位。'}],
  touch: ['点击位置', '每组都在 Confirm 按钮的 (80, 112) 处点击一次。图中粉色圆圈按采集坐标标注，按下与释放的原始记录可打开 JSON 核对。', {
    show:'录到按下和释放各 1 条，两条坐标相同。', hide:'控件画面可见，指针记录为 0 条。'}],
  hidden: ['隐藏控件', '在包含输入框、图片和按钮的父面板上切换 hidden，并在面板内执行相同点击。', {
    false:'可见父面板及其内容，录到 2 条指针事件。', true:'整块面板显示 Hidden 占位，无子控件内容，指针记录为 0 条。'}],
  default: ['SDK 默认值', '直接采集初始状态，与同一场景的开放设置比较。', {
    default:'文本与图片均遮盖，保留控件结构，录到 2 条指针事件。'}]
};
const summary = 'Qt 5.15.2 与 6.8.3 的 Widgets、QML 各有 14 组，共 56 组。包含文本、图片、点击位置、整块控件隐藏、SDK 默认设置，以及只给一个普通输入框打码的编辑前后对照。';
const filename = (dir, name) => path.join(dir, name);
const read = (dir, name) => fs.readFileSync(filename(dir, name), 'utf8');
function write(dir, name, content) { fs.writeFileSync(filename(dir, name), content); }
function display(family) { return family === 'qml' ? 'Qt Quick / QML' : 'Qt Widgets'; }
function asset(file) { return '../' + file; }
function picture(file, alt) {
  return `<a href="${asset(file)}"><img src="${asset(file)}" width="332" height="158" alt="${alt}"></a>`;
}
function renderGallery(rows) {
  const panels = [];
  for (const qt of ['6.8.3','5.15.2']) for (const family of ['widgets','qml']) {
    const cases = rows.filter(r => r.qtVersion === qt && r.family === family);
    const label = 'Qt ' + qt + ' · ' + display(family);
    const sections = Object.entries(groups).map(([group,[title,intro,values]]) => {
      const cards = Object.entries(values).map(([value,note]) => {
        const row = cases.find(r => r.group === group && r.value === value);
        if (group === 'singleInput') {
          const stage = value === 'initial' ? '编辑前' : '编辑后';
          return `<figure><figcaption>${stage} · Qt 原图</figcaption>${picture(row.original,label+' '+stage+'原图')}</figure><figure><figcaption>${stage} · 回放</figcaption>${picture(row.replay,label+' '+stage+'回放')}<p>${note}</p><a href="${asset(row.scene)}">采集 JSON</a></figure>`;
        }
        const qml = family === 'qml' && qmlValues[group] ? `<small>Replay.${qmlValues[group][value]}</small>` : '';
        return `<figure><figcaption><code>${value}</code> ${qml}</figcaption>${picture(row.replay, label + ' ' + group + '.' + value + ' 回放')}<p>${note}</p><a href="${asset(row.scene)}">采集 JSON</a></figure>`;
      });
      if (group === 'default') {
        const reference = cases.find(r => r.group === 'touch' && r.value === 'show');
        cards.unshift(`<figure><figcaption>开放设置 · 对照</figcaption>${picture(reference.replay, '文本图片可见，保留点击标记')}<p>allow / maskNone / show / false</p><a href="${asset(reference.scene)}">对照 JSON</a></figure>`);
      }
      return `<section data-group="${group}"><h3>${title}</h3><p>${intro}</p><div class="cards">${cards.join('')}</div></section>`;
    });
    panels.push(`<article data-version="${qt}" data-family="${family}"><h2>${label}</h2><div class="original"><figure><figcaption>父面板策略 · Qt 原图</figcaption>${picture(cases[0].original,label+' 父面板原图')}</figure><p>父面板的开放对照设为 <code>text.allow</code>、<code>image.maskNone</code>、<code>touch.show</code> 和 <code>hidden=false</code>。SDK 默认组使用初始配置。单个输入框的原图列在对应回放旁。</p></div>${sections.join('')}</article>`);
  }
  return `<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>Qt Replay 隐私设置对照</title><style>
  *{box-sizing:border-box}body{margin:0;color:#182c3c;background:#f5f7f9;font:15px/1.6 system-ui,sans-serif}main{max-width:1200px;margin:auto;padding:24px}a{color:#145c75}h1,h2,h3{line-height:1.3}h1{margin:.5em 0}h3{margin:0;font-size:20px}header p,section>p{margin:8px 0 15px}.filters{display:flex;gap:16px;flex-wrap:wrap;padding:12px 0;border-block:1px solid #ccd7dc}select{font:inherit;margin-left:5px}.original{display:flex;align-items:center;gap:24px}.original p{max-width:550px}section{margin:24px 0;padding:18px;background:white;border:1px solid #d6dfe3;border-radius:8px}.cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(230px,100%),1fr));gap:14px}figure{margin:0;min-width:0}figcaption{font-weight:650;margin:0 0 8px}img{display:block;width:100%;max-width:332px;height:auto;border:1px solid #b6c5cc}figure p{margin:7px 0;font-size:14px}code{font-family:Consolas,monospace}.original figure{width:332px;max-width:100%;flex-shrink:0}[hidden]{display:none!important}@media(max-width:650px){main{padding:14px}.original{display:block}.filters{gap:8px}section{padding:12px}}@media print{article[hidden],section[hidden]{display:block!important}.filters{display:none}}
  section[data-group="singleInput"] .cards{grid-template-columns:repeat(2,minmax(0,332px))}@media(max-width:600px){section[data-group="singleInput"] .cards{grid-template-columns:1fr}}
  </style><main><header><a href="../index.html#privacy-mask">返回全控件报告</a><h1>Qt Replay 隐私设置对照</h1><p>${date} · ${summary} 回放画面由 Web Console 转换器渲染 SDK 采集的 wireframes。</p></header>
  <div class="filters" hidden><label>Qt 版本<select id="version"><option>6.8.3</option><option>5.15.2</option></select></label><label>框架<select id="family"><option value="widgets">Widgets</option><option value="qml">Qt Quick / QML</option></select></label><label>设置<select id="group"><option value="all">全部</option>${Object.entries(groups).map(([id,[name]])=>`<option value="${id}">${name}</option>`).join('')}</select></label></div>
  ${panels.join('\n')}</main><script>
  const filters=document.querySelector('.filters'); filters.hidden=false;
  function update(){const version=document.querySelector('#version').value,family=document.querySelector('#family').value,group=document.querySelector('#group').value;
    for(const panel of document.querySelectorAll('article')) panel.hidden=panel.dataset.version!==version||panel.dataset.family!==family;
    for(const original of document.querySelectorAll('.original')) original.hidden=group==='singleInput';
    for(const section of document.querySelectorAll('[data-group]')) section.hidden=group!=='all'&&section.dataset.group!==group;}
  if(location.hash==='#singleInput')document.querySelector('#group').value='singleInput';
  filters.addEventListener('change',update);update();
  </script></html>`;
}

// Add the independent privacy run without changing the control inventory totals.
function integrate(dir, names, rows) {
  const section = `<section id="privacy-mask"><h2>Privacy mask 隐私设置对照</h2><p>${summary} <a href="${gallery}#singleInput">查看指定单个输入框打码</a> · <a href="${gallery}">全部隐私设置</a></p></section>`;
  const html = read(dir,names.html).replace(/<section id="privacy-mask">[\s\S]*?<\/section>\s*/, '');
  const anchor = '<section id="image-photos">';
  if (!html.includes(anchor)) throw Error('Missing review section');
  write(dir,names.html,html.replace(anchor,section+'\n'+anchor));
  const paragraph = `[Privacy mask 隐私设置对照](${gallery}) · ${summary} [查看单个输入框编辑前后对比](${gallery}#singleInput)`;
  const md = read(dir,names.md).replace(/\n\[Privacy mask 隐私设置对照\].*\n/, '\n');
  write(dir,names.md,md.replace(/^(#[^\n]*\n)\s*/, '$1\n'+paragraph+'\n\n'));
  const data = JSON.parse(read(dir,names.json));
  data.privacyReview = {date, gallery, baseline:{text:'allow', image:'maskNone', touch:'show', hidden:false}, cases:rows};
  write(dir,names.json,JSON.stringify(data,null,2));
  const csv = read(dir,names.csv).split(/\r?\n/).filter(l=>l && !l.includes(',"Privacy mask / '));
  const quote = v => '"'+String(v).replaceAll('"','""')+'"';
  for (const r of rows) csv.push([r.qtVersion,r.family,'Privacy mask / '+r.group+' / '+r.value,'✅',groups[r.group][2][r.value],date,r.replay,'',''].map(quote).join(','));
  write(dir,names.csv,csv.join('\r\n'));
}
const current = {html:'index.html',md:'report.md',json:'report.json',csv:'records.csv'};
if (require.main === module) {
  const rows = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
  write(root,gallery,renderGallery(rows));
  integrate(root,current,rows);
}
module.exports = {integrate};
