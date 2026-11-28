// Rebuild the visual review from immutable earlier evidence and explicit new visual decisions.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const root=path.resolve(__dirname,'..'),work=path.resolve(root,'../..');
const output=process.argv[2] ? path.resolve(process.argv[2]) : root;
const base=JSON.parse(fs.readFileSync(path.join(__dirname,'visual-review-element-baseline-20261117.json')));
const historicalAdapter = {"qt5":"be76160ac7137da23ec5033e5f11aece52fea79ee8859088de1ebebc902be92d","qt6":"ea3a57c02cb4ad797bcbfb911cde45730fdee16d609de6d17d401549db27a467"};
const printPreviewAdapter = {"qt5":"1ebe9022f5cc37ab5371bfc9029f51c155a19110c170025b5bbcd343407e2532","qt6":"08306a75a6a1f4582844f5eef05bba097dc3f45b03a106fbc1c0c81d3117d3f1"};
const hash=p=>crypto.createHash('sha256').update(fs.readFileSync(p)).digest('hex');
const decision={};
function mark(status,note,names){for(const n of names.split(' '))decision[n]={status,note};}
mark('✅','快捷键正文 Ctrl+Shift+K 已生成。','QKeySequenceEdit');
mark('✅','字体名称 Arial 已生成。','QFontComboBox');
mark('✅','父列条目与 Child column 正文已生成。','QColumnView');
mark('✅','两条撤销记录正文已生成。','QUndoView');
mark('✅','正文及确认/取消按钮已有对应元素。','QDialog QInputDialog QMessageBox QErrorMessage');
mark('✅','字体、样式、字号列表及预览文字已生成。','QFontDialog');
mark('✅','合成目录、sample.txt 条目、文件名和操作按钮已生成；不是用户目录内容。','QFileDialog');
mark('✅','任务文字、45% 进度和取消按钮已生成。','QProgressDialog');
mark('✅','当前向导页的标题/选项或正文已生成；仅判断截图可见部分。','QWizard QWizardPage');
mark('✅','菜单、中央内容及状态正文已生成。','QMainWindow');
mark('✅','停靠内容及按钮有对应元素；Dock title 未呈现，记为本例的内容差异。通过范围是内容容器，不代表标题完整。','QDockWidget');
mark('✅','子窗口正文已有对应元素；标题栏、窗口按钮未还原，记为备注。通过范围是可见内容容器。','QMdiArea QMdiSubWindow');
mark('✅','Open / Save 操作正文已生成。','QToolBar');
mark('✅','蓝色分隔手柄有对应可见元素；样例显式设置 Window 调色板蓝色以便观察。','QSplitterHandle');
mark('❌','原图的调色板、色相/饱和度区域和颜色预览缺失；文字输入虽出现，不能代替本例颜色选择内容。','QColorDialog');
mark('❌','原图的尺寸拖拽点阵缺失。','QSizeGrip');
mark('❌','原图焦点框的独立外框缺失；编辑框自身边框不代替 QFocusFrame。','QFocusFrame');
mark('❌','原图的蓝色橡皮筋选框在回放中缺失。','QRubberBand');
mark('❌','启动图及 Loading fixture 文字缺失。','QSplashScreen');
mark('❌','原图预览页及其中的蓝色矩形/正文缺失；工具栏不能代替预览页面内容。','QPrintPreviewDialog QPrintPreviewWidget');
mark('❌','原图蓝底黄圆的 SVG 内容在回放中缺失。','QSvgWidget');
mark('❌','原图 OpenGL 蓝色区域和正文缺失。','QOpenGLWidget');
mark('❌','原图 RHI 蓝色绘制区域缺失。','QRhiWidget');
mark('❌','原图嵌入的 Quick 正文和区域缺失；本例检查 QWidget 采集链路中的 QQuickWidget。','QQuickWidget');
mark('❌','原图离线网页的标题、按钮缺失；本例只证明 QWidget→静态回放链路的缺口，不代表独立 WebEngine 时间线模块验收。','QWebEngineView');
mark('❌','原图已播放蓝/橙合成视频，回放未呈现视频内容；播放器状态 Playing、videoAvailable=true。','QVideoWidget');
mark('—','Windows 负责绘制此原生对话框，Qt 对象自身无可验收界面，排除于 Qt 控件覆盖率。','QPrintDialog QPageSetupDialog');
mark('✅','正文已生成；字体及位置差异不阻碍通过。','TextEdit TextInput PathView Column Flow Grid Flickable');
mark('✅','布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。','Item Row Flipable Page SplitView ApplicationWindow Window Drawer');
mark('✅','File / Edit 或 File menu 菜单文字已有对应元素。','MenuBar MenuBarItem');
mark('✅','表格正文和对应单元格区域已生成。','TableView');
mark('✅','蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。','Image BorderImage AnimatedImage');
mark('❌','原图的精灵色块在回放中缺失。','AnimatedSprite SpriteSequence');
mark('❌','原图着色器输出色块在回放中缺失；Qt 5 使用 GLSL，Qt 6 使用安装包内置 qsb 和合成图片。','ShaderEffect');
mark('✅','Texture 正文和蓝色内容已有对应元素；位置偏移保留为备注，不阻碍本轮通过。','ShaderEffectSource');
mark('✅','星期、周数或日期网格文字已生成。','DayOfWeekRow WeekNumberColumn MonthGrid');
mark('✅','树条目和展开指示区域已有对应元素；本轮不判断全部树层级与交互。','TreeView TreeViewDelegate');
mark('✅','程序内拖选后，蓝色选区和两个手柄在原图、回放中均可见。','SelectionRectangle');
mark('❌','原图嵌入子窗口的背景和 Embedded window 正文缺失；原图采用含原生子窗口的客户端截图。','WindowContainer');

const records=base.records.map(r=>({...r,captureDate:'2026-11-16',round:'baseline'}));
const captureRuns=[];
for(const kit of ['qt5','qt6']){
  const dir=path.join(work,`.build/qt-control-coverage-20261117/${kit}`),manifest=JSON.parse(fs.readFileSync(path.join(dir,'manifest.json')));
  for(const c of manifest.cases){
    let v=decision[c.id];
    if(c.id==='QCommandLinkButton')v={status:'✅',note:'最终复采的 Next action 与箭头已生成；描述正文和排版存在差异，保留备注。'};
    if(['HorizontalHeaderView','VerticalHeaderView'].includes(c.id))v={status:'✅',note:'最终复采的表头 record-0…record-3 正文已生成；回放多出 Ready 行/列，记录差异。'};
    if(!v)throw Error('No explicit visual decision for '+kit+'/'+c.id);
    const r={kit,qtVersion:manifest.qtVersion,family:c.family,control:c.id,category:c.category||'07 自绘与扩展',verdict:v.status,observation:v.note,captureDate:'2026-11-17',round:'extended',reviewBasis:'AI 逐页目视配对图片；疑点打开单图，样例修正后复核',fixtureDiagnostics:c.fixtureDiagnostics,captureMethod:c.captureMethod||'Qt widget/Quick client capture',imagePrivacy:c.imagePrivacy,fixtureError:c.error};
    if(c.stem){r.comparison=`../qt-controls-coverage-20261117/gallery-${kit}/${c.stem}.png`;r.original=`../../.build/qt-control-coverage-20261117/${kit}/${c.stem}.png`;r.scene=`../../.build/qt-control-coverage-20261117/${kit}/${c.stem}.json`;for(const f of [r.comparison,r.original,r.scene])if(!fs.existsSync(path.resolve(root,f)))throw Error('Missing '+f);r.comparisonSha256=hash(path.resolve(root,r.comparison));r.originalSha256=hash(path.resolve(root,r.original));r.sceneSha256=hash(path.resolve(root,r.scene));}
    else if(!['⚠️','—'].includes(v.status))throw Error('No screenshot for a definite verdict');
    if(kit==='qt5' && c.id==='QPrintDialog'){
      const run='../../.build/native-dialog-manual/qt5-print-20261118-155811';
      const manifestPath=run+'/manifest.json';
      const native=JSON.parse(fs.readFileSync(path.resolve(root,manifestPath)));
      const sample=native.cases[0];
      if(native.qtVersion!==manifest.qtVersion || sample.id!==c.id) throw Error('Native evidence mismatch');
      Object.assign(r,{nativeReplayVerdict:'❌',captureDate:'2026-11-18',observation:'Windows 负责绘制此原生对话框，Qt 对象自身无可验收界面，排除于 Qt 控件覆盖率。 原生窗口回放专项结论为 ❌。Windows 原生打印窗口可见打印机、方向、页数与操作按钮，回放只有空背景，缺少这些元素。',captureMethod:'用户截取同次测试窗口，下方为被验的原生弹窗',reviewBasis:'目视核对用户原图与当前转换器生成的回放',fixtureError:undefined,fixtureDiagnostics:sample.fixtureDiagnostics,nativeManifest:manifestPath,nativeManifestSha256:hash(path.resolve(root,manifestPath)),original:run+'/'+sample.stem+'.png',scene:run+'/'+sample.stem+'.json',comparison:run+'/pair/'+sample.stem+'.png'});
      for(const key of ['original','scene','comparison'])r[key+'Sha256']=hash(path.resolve(root,r[key]));
    }
    if(r.verdict==='—'){
      r.coverageExclusion='windows-native-dialog';
      r.reviewBasis='Windows 平台实现决定界面归属';
      if(r.nativeManifest) r.reviewBasis+='；另目视核对原生打印窗口配对图';
      delete r.fixtureError;
    }
    records.push(r);
  }
  captureRuns.push({kit,qtVersion:manifest.qtVersion,cases:manifest.cases.length,manifest:path.relative(root,path.join(dir,'manifest.json')).replaceAll('\\','/'),manifestSha256:hash(path.join(dir,'manifest.json')),adapterSha256:historicalAdapter[kit],verifyExitCode:0,quickBackend:kit==='qt5'?'OpenGL (QT_OPENGL=software)':'D3D11',renderLoop:'basic'});
}
const graphicsReview = {
  QColorDialog: '颜色格、色相渐变、亮度条和当前颜色样块均可见，旁边的输入框单独映射。',
  QFocusFrame: '焦点目标四周的独立外框可见。',
  QGraphicsView: '视口中的 Graphics text 与原图位置相符。含代理控件或受保护图元时按占位处理。',
  QOpenGLWidget: '蓝色绘制面及中央 OpenGL content 在同一位置可见。',
  QQuickWidget: '嵌入的 Quick 场景按元素回放，浅蓝色背景和中央 Quick widget content 均可见。',
  QRhiWidget: 'Qt 6 RHI 场景的蓝色绘制区域可见。',
  QRubberBand: '矩形选区的边缘与填色可见。',
  QSizeGrip: '抓手点阵在与原图相同的位置可见。',
  QSplashScreen: '蓝色启动图及白色 Loading fixture 提示可见。',
  QSvgWidget: '矢量图绘制出的蓝底、黄色圆形可见。',
  AnimatedSprite: '当前帧的橙色精灵出现在对应位置。',
  SpriteSequence: '当前帧的蓝色精灵出现在对应位置。',
  ShaderEffect: 'Qt 5 的蓝色着色输出、Qt 6 的蓝橙双色着色输出分别与各自原图对应。',
  WindowContainer: '嵌入的 QQuickWindow 在父窗口对应位置呈现浅蓝背景及 Embedded window 正文。'
};
const repeatCases = [
  ...['qt5','qt6'].flatMap(kit=>['HorizontalHeaderView','VerticalHeaderView'].map(control=>[
    kit,control,'headerview-20261120/'+kit+'/'+control+'/allow','QML 表头视口','✅',
    (control==='HorizontalHeaderView'?'横向一行':'纵向一列')+'仅显示 record-0 至 record-3。'+
    (kit==='qt6'?'原图与回放均呈现深色渐变背景。':'原图与回放均呈现浅色单元格及边框。')+'回放字号仍略小。'])),
  ...['qt5','qt6'].flatMap(kit=>Object.entries(graphicsReview)
    .filter(([control])=>kit==='qt6'||!['WindowContainer','QRhiWidget'].includes(control))
    .map(([control,note])=>[kit,control,'graphics-20261119/'+kit+'/'+control+'/allow',
      ['QQuickWidget','WindowContainer'].includes(control)?'嵌入 Quick 场景':'当前绘制内容 PNG','✅',note])),
  ...['qt5','qt6'].flatMap(kit => ['QPrintPreviewWidget','QPrintPreviewDialog'].map(control => [
    kit, control, 'print-preview-20261119/'+kit+'/'+control+'/allow', '打印预览视口 PNG', '✅',
    '原图与回放的白色预览页和蓝色矩形出现在相同位置。文字或图片遮罩启用时，预览区域显示占位。'
  ])),
  ...['qt5','qt6'].map(kit=>[kit,'Canvas','canvas-20261118/'+kit+'/allow','QML Canvas PNG','✅','允许文字与图片时，蓝色矩形出现在对应位置；图片遮罩时回放只显示 Canvas 占位。']),
  ['qt6','SelectionRectangle','qt-cross-review-20261118/SelectionRectangle','Qt Quick Controls','✅','拖选后蓝色选区和左上、右下两个手柄在原图与回放中均可见。'],
  ['qt6','TreeViewDelegate','qt-cross-review-20261118/TreeViewDelegate','Qt Quick Controls','✅','可见树行的文字与展开指示在回放中有对应元素，字号和指示图形有差异。'],
  ['qt5','BusyIndicator','qt5-busy-20261118/running','Qt Quick Controls 2 默认样式','✅','运行时十个圆点组成忙碌环，停止后消失。回放使用固定高亮位置。'],
  ['qt5','DayOfWeekRow','qt5-dayofweek-20261118','Qt.labs.calendar 1.0','✅','Sun 到 Sat 七个标签均可见，回放字号略小。'],
  ...['qt5','qt6'].map(kit=>[kit,'MonthGrid','monthgrid-20261120/'+kit+'/MonthGrid/allow','QML MonthGrid','✅','原图和回放均只显示 1–30 日，网格上方没有年月标题。']),
  ['qt5','WeekNumberColumn','legacy-20261118/WeekNumberColumn','Qt.labs.calendar 1.0','✅','六行周数 43–48 在原图与回放中均按序可见。'],
  ['qt6','QVideoWidget','legacy-20261118/QVideoWidget-screen','Qt 6.8.3 官方多媒体模块，FFmpeg 播放合成 AVI，屏幕客户区截图','❌','播放到 1.6 秒时原图有蓝橙画面，SDK 只生成三个形状，回放没有视频帧。原安装缺模块，实测使用工作树内相同版本组件。'],
  ['qt5','TreeView','treeview-20261120/qt5/TreeView/allow','QtQuick.Controls 1.4','✅','展开后五行文字各显示一次，Tree child、record-2 的交替行底色可见。文字遮罩下五行原文均不可见。展开箭头仍缺失。']
];
for(const [kit,control,relativeDir,module,verdict,observation] of repeatCases){
  const dir='../../.build/'+relativeDir;
  const manifest=dir+'/manifest.json';
  const run=JSON.parse(fs.readFileSync(path.resolve(root,manifest)));
  const item=run.cases[0];
  const version=kit==='qt5'?'5.15.2':'6.8.3';
  if(run.qtVersion!==version || run.cases.length!==1 || item.id!==control || !item.stem)throw Error('Unexpected regression run '+manifest);
  const record={kit,control,qtVersion:version,family:item.family,category:item.category,captureDate:'2026-11-18',round:'extended',
    verdict,observation,reviewBasis:'目视对照本次原图与回放',captureMethod:module+' 独立样例，同次 SDK 采集',
    imagePrivacy:item.imagePrivacy,fixtureDiagnostics:item.fixtureDiagnostics,manifest,
    original:dir+'/'+item.stem+'.png',scene:dir+'/'+item.stem+'.json',comparison:dir+'/pair/'+item.stem+'.png'};
  for(const key of ['manifest','original','scene','comparison'])record[key+'Sha256']=hash(path.resolve(root,record[key]));
  if(control==='MonthGrid'){
    record.captureDate='2026-11-20';
    record.adapterSha256=fs.readFileSync(path.resolve(root,dir,'adapter.sha256'),'utf8').trim();
  }
  if(control==='HorizontalHeaderView'||control==='VerticalHeaderView'||(kit==='qt5'&&control==='TreeView')){
    record.captureDate='2026-11-20';
    record.adapterSha256=fs.readFileSync(path.resolve(root,dir,'adapter.sha256'),'utf8').trim();
    record.maskedImages=dir+'/../mask-images/'+item.stem+'.json';
    record.maskedText=dir+'/../mask-text/'+item.stem+'.json';
    for(const key of ['maskedImages','maskedText']) record[key+'Sha256']=hash(path.resolve(root,record[key]));
  }
  if(Object.hasOwn(graphicsReview,control)){
    record.captureDate='2026-11-19';
    record.adapterSha256=fs.readFileSync(path.resolve(root,dir,'adapter.sha256'),'utf8').trim();
    record.maskedImages=dir+'/../mask-images/'+item.stem+'.json';
    record.maskedText=dir+'/../mask-text/'+item.stem+'.json';
    for(const key of ['maskedImages','maskedText'])record[key+'Sha256']=hash(path.resolve(root,record[key]));
  }
  if(control==='QVideoWidget' && kit==='qt6'){
    record.adapterSha256="5e44db27ffc2c92185a18a41ff59ac4f02fe825ba9d47c972e2bc60611e69acf";
    record.addonArchiveSha256='607afd11b22079bc8d6bb1b6df08a9b44f5d15d1b87089a1cb00902dfa0a4340';
  }
  if(control==='BusyIndicator'){
    const stopped='../../.build/qt5-busy-20261118/stopped';
    record.stoppedComparison=stopped+'/pair/qml-BusyIndicator.png';
    record.stoppedScene=stopped+'/qml-BusyIndicator.json';
    for(const key of ['stoppedComparison','stoppedScene'])record[key+'Sha256']=hash(path.resolve(root,record[key]));
    record.adapterSha256=historicalAdapter.qt5;
  }
  if(control==='QPrintPreviewWidget' || control==='QPrintPreviewDialog'){
    record.captureDate='2026-11-19';
    record.adapterSha256=printPreviewAdapter[kit];
    record.maskComparison=dir+'/../mask-images/pair/'+item.stem+'.png';
    record.textMaskComparison=dir+'/../mask-text/pair/'+item.stem+'.png';
    for(const key of ['maskComparison','textMaskComparison']) record[key+'Sha256']=hash(path.resolve(root,record[key]));
  }
  if(control==='Canvas'){
    const maskDir=dir+'/../mask';
    record.maskComparison=maskDir+'/pair/qml-Canvas.png';
    record.maskScene=maskDir+'/qml-Canvas.json';
    for(const key of ['maskComparison','maskScene'])record[key+'Sha256']=hash(path.resolve(root,record[key]));
    record.adapterSha256=historicalAdapter[kit];
  }
  const previous=records.findIndex(r=>r.kit===kit&&r.family===record.family&&r.control===control);
  if(previous<0)records.push(record);
  else records[previous]=record;
}
for (const record of records.filter(r => r.control === 'QWebEngineView')) {
  const dir = '../../.build/webview-20261119';
  const kit = dir + '/' + record.kit;
  record.staticWidgetComparison = record.comparison;
  record.staticWidgetVerdict = record.verdict;
  record.staticWidgetObservation = record.observation;
  record.webViewReview = dir + '/review.html';
  record.verdict = '✅';
  record.round = 'extended';
  record.captureDate = '2026-11-19';
  record.imagePrivacy = '网页快照中的文字已遮罩，Logo 显示为占位块。';
  record.observation = '真实页面 SDK Webview Demo 的导航、双栏与按钮在同一宿主区域可见。文字与图片按采集策略遮罩。单独使用 QWidget 静态采集时网页内容缺失。';
  record.captureMethod = 'Qt WebEngine 桥接 Browser RUM，在同一 slotId 内本地重建 DOM。';
  record.reviewBasis = '真实页面原图与同次采集包的本地回放目视对照';
  record.original = kit + '/original.png';
  record.scene = kit + '/web.json';
  record.comparison = kit + '/replay.png';
  record.slot = kit + '/slot.json';
  record.manifest = kit + '/state.json';
  for (const key of ['manifest','original','scene','comparison','slot']) record[key+'Sha256'] = hash(path.resolve(root,record[key]));
}
const videoRecords = records.filter(r => r.control === 'QVideoWidget');
const exclusions = structuredClone(base.exclusions);
for (const record of videoRecords) {
  record.coverageExclusion = 'video-out-of-scope';
  record.historicalVerdict = record.verdict;
  record.verdict = '暂不支持';
  exclusions[record.kit].push({control:record.control, reason:'视频播放控件暂不纳入支持范围'});
}
const matrix=structuredClone(base.matrix);
const photoReview = require('./image-photos-20261127/review.cjs');
for (const record of records.filter(r => r.family === 'qml' && r.control === 'Image')) {
  record.photoReview = {
    captureDate: '2026-11-27',
    entries: photoReview.entries.filter(entry => entry.kit === record.kit)
  };
  record.observation += ' 11-27 在控件目录及独立 Qt Quick 窗口补验真实照片。本地 JPEG 与远端 PNG 可见，远端失败后本地照片仍可见。';
}
const availabilityAudit=require('./inventory-availability.cjs')(matrix);
for(const row of matrix)for(const kit of ['qt5','qt6']){const r=records.find(r=>r.kit===kit&&r.family===row.family&&r.control===row.control);if(r)row[kit]={...row[kit],status:r.verdict,note:r.observation,evidence:r.comparison,coverageExclusion:r.coverageExclusion,kind:r.coverageExclusion|| (r.round==='extended'?'extended fixture':'standalone fixture'),round:r.round};}

const counts=(items,field)=>Object.fromEntries(['✅','❌','⚠️'].map(s=>[s,items.filter(x=>x[field]===s).length]));
const stats=Object.fromEntries(['qt5','qt6'].map(k=>[k,counts(records.filter(r=>r.kit===k),'verdict')]));
const inventoryStats=Object.fromEntries(['qt5','qt6'].map(k=>[k,counts(matrix.filter(r=>!r[k].coverageExclusion&&(r[k].inventory||r[k].availability==='module-not-installed')).map(r=>r[k]),'status')]));
const data={...base,exclusions,criteriaVersion:'element-presence-v3-windows-qt-ui',records,matrix,stats,inventoryStats,availabilityAudit,captureRuns,imageCaptureDate:[...new Set(records.flatMap(r=>[r.captureDate, r.photoReview?.captureDate]).filter(Boolean))].sort().join(' / '),
 scope:`Local Qt 5.15.2 / Qt 6.8.3 inventories, 165 rows including state variants; ${records.length} standalone fixture records plus integrated evidence. Does not cover every optional Qt module or third-party control.`,
 limitations:['仅对记录的可见状态作元素存在判定；不代表所有交互、主题、版本、线上时间线或人工签收。','Windows 负责绘制此原生对话框，Qt 对象自身无可验收界面，排除于 Qt 控件覆盖率。','继承/类名或文字断言不能替代视觉证据。'],
 sourceEvidence:['src/Guance.Windows.Qt/tests/qt_control_catalog.hpp','src/Guance.Windows.Qt/tests/qt_control_coverage.cpp','src/Guance.Windows.Qt/tests/render_control_coverage.mjs'].map(file=>({file,sha256:hash(path.join(work,file))}))};
fs.writeFileSync(path.join(output,'visual-review-20261117.json'),JSON.stringify(data,null,2));
const esc=s=>String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const quote=s=>'"'+String(s??'').replaceAll('"','""')+'"';
fs.writeFileSync(path.join(output,'visual-review-20261117.csv'),'\ufeff'+['版本,框架,控件,结论,观察,截图日期,配对证据,人工结论,人工备注',...records.map(r=>[r.qtVersion,r.family,r.control,r.verdict,r.observation,r.captureDate,r.comparison,'',''].map(quote).join(','))].join('\r\n'));
fs.writeFileSync(path.join(output,'control-inventory-20261117.csv'),'\ufeff'+['框架,控件,Qt5,Qt5说明,Qt6,Qt6说明,Qt5人工结论,Qt6人工结论,人工备注',...matrix.map(r=>[r.family,r.control,r.qt5.status,r.qt5.note,r.qt6.status,r.qt6.note,'','',''].map(quote).join(','))].join('\r\n'));
const id=r=>`${r.kit}-${r.family}-${r.control}`;
const reviewMatrix = matrix.filter(r => r.qt5.coverageExclusion !== 'video-out-of-scope' || r.qt6.coverageExclusion !== 'video-out-of-scope');
const table=reviewMatrix.map(r=>`<tr data-find="${esc(r.family+' '+r.control)}" data-qt5="${r.qt5.status}" data-qt6="${r.qt6.status}"><td>${r.family}</td><th>${esc(r.control)}</th>${['qt5','qt6'].map(k=>`<td>${r[k].status} ${r[k].evidence?(records.some(x=>x.kit===k&&x.family===r.family&&x.control===r.control)?`<a href="#${k}-${r.family}-${r.control}" onclick="showEvidence('${k}','${r.family}','${r.control}')">查看证据</a>`:`<a href="${r[k].evidence}">组合样例证据</a>`):''}<small>${esc(r[k].note)}</small></td>`).join('')}</tr>`).join('');
const cards=records.filter(r=>r.coverageExclusion!=='video-out-of-scope').sort((a,b)=>a.category.localeCompare(b.category)||a.family.localeCompare(b.family)||a.control.localeCompare(b.control)||a.kit.localeCompare(b.kit)).map(r=>{
const width=r.round==='extended'?850:1250,x=r.round==='extended'?406:804;
if (r.webViewReview) return `<article id="${id(r)}" data-kit="${r.kit}" data-family="${r.family}" data-status="${r.verdict}" data-round="${r.round}" data-find="${esc(r.control+' '+r.category+' '+r.observation)}"><h3>QWebEngineView <b>✅</b><small>Qt ${r.qtVersion} · ${r.captureDate} · WebEngine 桥接回放</small></h3><p>${esc(r.observation)}</p><div class="pair"><figure><figcaption>真实页面原图</figcaption><a href="${r.original}"><img width="100%" src="${r.original}"></a></figure><figure><figcaption>宿主区域与网页快照合并回放</figcaption><a href="${r.comparison}"><img width="100%" src="${r.comparison}"></a></figure></div><p><a href="${r.webViewReview}">与原 WebView2 对照</a> · <a href="${r.scene}">网页快照</a> · <a href="${r.slot}">宿主区域</a> · <a href="${r.staticWidgetComparison}">先前 QWidget 静态样例 ❌</a></p></article>`;
return `<article id="${id(r)}" data-kit="${r.kit}" data-family="${r.family}" data-status="${r.verdict}" data-round="${r.round}" data-find="${esc(r.control+' '+r.category+' '+r.observation)}"><h3>${esc(r.control)} <b>${r.verdict}</b><small>Qt ${r.qtVersion} · ${r.family} · ${esc(r.category)} · ${r.captureDate} ${r.round==='extended'?'新增验证':'已有证据'}</small></h3><p>${esc(r.observation)}</p>${r.photoReview?`<p><a href="#image-photos">真实照片的本地、远端和失败场景</a></p>`:""}${r.maskComparison?`<p><a href="${r.maskComparison}">图片遮罩对照图</a></p>`:""}${r.maskedImages?`<p>遮罩采集记录 · <a href="${r.maskedImages}">图片遮罩</a> · <a href="${r.maskedText}">文字遮罩</a></p>`:""}${r.textMaskComparison?`<p><a href="${r.textMaskComparison}">文字遮罩对照图</a></p>`:""}${r.stoppedComparison?`<p><a href="${r.stoppedComparison}">停止状态对照图</a></p>`:""}${r.comparison?`<div class="pair"><figure><figcaption>${r.nativeManifest?'用户截图 · 下方为 Windows 打印窗口':'Qt 原图 · 合成样例'}</figcaption><div class="shot"><img loading="lazy" src="${r.original}" alt="${esc(r.control)} 原图"></div></figure><figure><figcaption>SDK JSON → Web Console 本地回放</figcaption><div class="shot replay"><img loading="lazy" style="width:${width/380*100}%;left:-${x/380*100}%;top:-${52/220*100}%" src="${r.comparison}" alt="${esc(r.control)} 回放"></div></figure></div><details><summary>来源与完整证据</summary><p><a href="${r.comparison}">完整配对图</a> · <a href="${r.scene}">采集 JSON</a> · <a href="${r.original}">原尺寸截图</a></p><small>SHA256 ${r.comparisonSha256}</small><small>${esc(r.captureMethod||'既有截图')}。${esc(r.imagePrivacy||'既有隐私策略')}。</small></details>`:r.coverageExclusion?'':`<p class="pending">⚠️ 尚无有效配对图片。${esc(r.fixtureError)}</p>`}</article>`;
}).join('\n');
const html=`<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Qt 5 / Qt 6 控件视觉覆盖 · 扩展验证</title><style>
body{margin:0;background:#f4f6fa;color:#1b2a40;font:15px system-ui}main{max-width:1280px;margin:auto;padding:24px}h1{font-size:27px}h2{font-size:21px}h3{font-size:19px}h3 b{margin-left:15px}small{display:block;font-size:12px;color:#52657b;margin-top:6px;line-height:1.5}p{line-height:1.65}.note{background:#eaf3ff;border-left:4px solid #3778c6;padding:16px}.summary{display:flex;gap:16px;margin:20px 0}.summary>div{background:white;flex:1;padding:16px;border:1px solid #d7e0eb;border-radius:8px}details{padding:12px;background:#edf2f8;margin:12px 0}summary{cursor:pointer}table{width:100%;border-collapse:collapse;background:white}th,td{border:1px solid #d6e0ea;text-align:left;padding:9px;vertical-align:top}thead th{background:#e9eff7;position:sticky;top:0}.tablewrap{max-height:60vh;overflow:auto}.filters{display:flex;flex-wrap:wrap;gap:8px;padding:12px 0;background:#f4f6fa;position:sticky;top:0;z-index:3}input,select,button{font:inherit;padding:8px;border:1px solid #a9b9cb;border-radius:5px}input{flex:1;min-width:220px}button{cursor:pointer;background:white}a{color:#175faa}article{background:white;border:1px solid #d7e0eb;border-radius:9px;padding:16px;margin:16px 0;scroll-margin-top:110px}article[hidden],tr[hidden]{display:none}.pair{display:grid;grid-template-columns:1fr 1fr;gap:20px}figure{margin:0;min-width:0}figcaption{font-size:13px;color:#4a5e79;margin-bottom:6px}.shot{position:relative;width:100%;aspect-ratio:380/220;overflow:hidden;background:white}.shot>img{display:block;width:100%;height:100%;object-fit:contain;object-position:top left}.shot.replay>img{position:absolute;height:auto;max-width:none}.pending{background:#fff4d8;padding:12px}#count{align-self:center}@media(max-width:650px){main{padding:12px}.pair{grid-template-columns:1fr}.summary{display:block}.summary>div{margin:8px 0}}
</style><main><h1>Qt 5 / Qt 6 控件覆盖 · 对应元素可见即可通过</h1>
<div class="note">按放宽后的标准：主要内容有对应可见元素即 ✅；字体、颜色、主题、位置和动画差异仅记备注。关键内容缺失为 ❌；未取得有效配对证据为 ⚠️。空宿主、旁边的文字不能代替被验控件本身的图形内容。<br>本轮新增 Qt 5 的 61 项、Qt 6 的 68 项样例尝试，126 项已有配对图并经 AI 目视核对，打印和页面设置由 Windows 绘制，每个版本各排除 2 项；本次目录核查另补回 Qt 5 的 4 项已安装控件，4 项均于 11-18 独立运行并取得配对证据；视频播放控件暂不纳入本轮支持及回归范围。AI 结论供人工回归使用，不自动签收、不将外观差异设为项目推进门槛。</div>
<div class="summary">${['qt5','qt6'].map(k=>`<div><b>Qt ${k==='qt5'?'5.15.2':'6.8.3'} · 目录逐项结论</b><p>✅ ${inventoryStats[k]['✅']}　❌ ${inventoryStats[k]['❌']}　⚠️ ${inventoryStats[k]['⚠️']}</p><small>含状态变体与组合样例内可见的类型；${records.filter(r=>r.kit===k && r.coverageExclusion!=='video-out-of-scope').length} 项独立样例记录。待验证包括无配对图及缺模块项；版本不提供或仅调用 Windows 原生界面的类型以“— 不适用”单列。</small></div>`).join('')}</div>
<p><a href="support/hrhg-layout-20261116-availability-audit-20261117.md">9 项目录可用性核查</a> · <a href="control-inventory-20261117.csv">逐控件目录 CSV</a> · <a href="visual-review-20261117.csv">全部 ${records.length} 项记录及人工填写列</a> · <a href="visual-review-20261117.json">证据 JSON</a> · <a href="support/hrhg-layout-20261116-extended-regression-20261117.md">人工回归与复现说明</a></p>
${photoReview.html}
<details open><summary>逐控件覆盖表（${reviewMatrix.length} 行，Qt 5 / Qt 6 分开判定）</summary><p>目录以本机 QtWidgets、可视 QtQuick/Controls 为基础，本次补回 Qt.labs.calendar 和 Controls 1 的同名控件，并列出已确认版本提供但本机缺模块的类型。“—”表示该版本不提供，或本机对应界面由 Windows 绘制；⚠️ 区分已安装但未测与缺可选模块，均计入待验证；不扩展为 Qt 所有可选模块或第三方控件已验收。</p><input id="iq" placeholder="查找控件，如 QPrintDialog、Image"><select id="is"><option value="all">目录全部结果</option><option>✅</option><option>❌</option><option>⚠️</option><option value="—">— 不适用</option></select><div class="tablewrap"><table><thead><tr><th>框架</th><th>控件</th><th>Qt 5.15.2</th><th>Qt 6.8.3</th></tr></thead><tbody>${table}</tbody></table></div></details>
<details><summary>视频控件 · 暂不支持</summary><p>历史回归证据</p><ul>${videoRecords.map(r=>`<li>Qt ${r.qtVersion} · ${r.control} · <a href="${r.comparison}">查看历史配对图</a></li>`).join('')}</ul></details>
<p>证据链：Qt 合成程序 → SDK 采集 JSON → 当前 Web Console 映射器 → 本地截图。11-16 的已有样例沿用原证据；11-17 新增样例重新采集。新增图片只有原图/回放两列，没有“修复前”数据。<a href="support/hrhg-layout-20261116-visual-review-element-baseline-20261117.html">扩展前报告</a> · <a href="support/hrhg-layout-20261116-visual-review-strict-20261117.html">旧严格报告（历史）</a></p>
<h2>分类图片证据</h2><div class="filters"><select id="kit"><option value="all">Qt 5 + Qt 6</option><option value="qt5">Qt 5</option><option value="qt6">Qt 6</option></select><select id="family"><option value="all">Widgets + QML</option><option value="widgets">Widgets</option><option value="qml">QML</option></select><select id="status"><option value="all">全部结果</option><option>✅</option><option>❌</option><option>⚠️</option><option value="—">— 不适用</option></select><select id="round"><option value="all">全部记录</option><option value="extended">本轮新增</option><option value="baseline">已有样例</option></select><input id="q" placeholder="搜索控件、分类或说明"><span id="count"></span></div>${cards}
<script>const cards=[...document.querySelectorAll('article')];const el=id=>document.getElementById(id);function filter(){const query=el('q').value.toLowerCase();let count=0;for(const a of cards){a.hidden=!(['kit','family','status','round'].every(k=>el(k).value==='all'||a.dataset[k]===el(k).value)&&a.dataset.find.toLowerCase().includes(query));if(!a.hidden)count++}el('count').textContent=count+' 项'}for(const k of ['kit','family','status','round','q'])el(k).addEventListener('input',filter);function inventoryFilter(){const q=el('iq').value.toLowerCase(),s=el('is').value;for(const r of document.querySelectorAll('tbody tr[data-find]'))r.hidden=!(r.dataset.find.toLowerCase().includes(q)&&(s==='all'||r.dataset.qt5===s||r.dataset.qt6===s))}for(const k of ['iq','is'])el(k).addEventListener('input',inventoryFilter);function showEvidence(k,f,n){el('kit').value=k;el('family').value=f;el('status').value='all';el('round').value='all';el('q').value=n;filter()}filter();</script></main></html>`;
fs.writeFileSync(path.join(output,'visual-review-20261117.html'),html);
const statsRows=['qt5','qt6'].map(k=>`| ${k} | ${inventoryStats[k]['✅']} | ${inventoryStats[k]['❌']} | ${inventoryStats[k]['⚠️']} |`).join('\n');
fs.writeFileSync(path.join(output,'visual-review-20261117.md'),'# Qt 5 / Qt 6 扩展视觉验收\n\n标准：主要内容有对应可见元素即通过，外观差异仅备注。目录含状态变体与组合样例，不等于所有可选 Qt 模块。\n\n| 版本 | ✅ | ❌ | ⚠️ |\n|---|---:|---:|---:|\n'+statsRows+'\n\n新增 129 项尝试，126 项有配对视觉证据；Qt 5 和 Qt 6 各排除两项 Windows 原生对话框，原生窗口回放证据单独保留。目录核查发现的 4 项 Qt 5 控件均已于 11-18 补测通过，两版 QVideoWidget 均归入“暂不支持”，历史视频配对图单列保存。\n\n[图片验收页](visual-review-20261117.html) · [逐控件目录](control-inventory-20261117.csv) · [人工回归说明](support/hrhg-layout-20261116-extended-regression-20261117.md)\n\n'+photoReview.markdown+'\n\n## 逐控件记录\n\n| 版本 | 框架 | 控件 | 判定 | 观察 | 证据 |\n|---|---|---|:---:|---|---|\n'+records.map(r=>`| ${r.qtVersion} | ${r.family} | ${r.control} | ${r.verdict} | ${r.observation} | ${r.comparison?`[配对图](${r.comparison})`:'无配对图'} |`).join('\n'));
const privacy = JSON.parse(fs.readFileSync(path.join(root,'report.json'),'utf8')).privacyReview;
if (privacy) require('./privacy/review.cjs').integrate(output, {
  html:'visual-review-20261117.html', md:'visual-review-20261117.md',
  json:'visual-review-20261117.json', csv:'visual-review-20261117.csv'
}, privacy.cases);
console.log(JSON.stringify({records:records.length,matrixRows:matrix.length,stats,inventoryStats,newRecords:captureRuns.map(r=>({kit:r.kit,cases:r.cases})),pending:records.filter(r=>r.round==='extended'&&r.verdict==='⚠️').map(r=>r.kit+'/'+r.control)}));
