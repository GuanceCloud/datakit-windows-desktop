const fs=require('node:fs'),crypto=require('node:crypto');
module.exports=function correctAvailability(matrix){
  const root5='D:/Dev/Qt/5.15.2/msvc2019_64',root6='D:/Dev/Qt/6.8.3/msvc2022_64';
  const audit=[];
  const fileEvidence=file=>({file,sha256:crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex')});
  for(const control of ['DayOfWeekRow','MonthGrid','WeekNumberColumn','TreeView']){
    const legacy=control==='TreeView',module=legacy?'QtQuick.Controls 1':'Qt.labs.calendar 1.0';
    const file=`${root5}/qml/${legacy?'QtQuick/Controls':'Qt/labs/calendar'}/${control}.qml`;
    const evidence=fileEvidence(file);
    const row=matrix.find(r=>r.family==='qml'&&r.control===control);
    row.qt5={...row.qt5,status:'⚠️',kind:'no visual fixture',availability:'installed-outside-original-scan',
      note:`本机已安装 ${module}::${control}；此前只扫描 Controls 2/QtQuick 核心目录而漏列。该 Qt 5 实现尚无配对视觉证据，不能沿用 Qt 6 结论。`,
      inventory:{family:'qml',module,control,evidence:file},availabilityEvidence:[evidence]};
    audit.push({kit:'qt5',control,classification:'原扫描范围遗漏',evidence:[evidence]});
  }
  for(const [control,since,url] of [
    ['SelectionRectangle','6.2','https://doc.qt.io/qt-6.8/qml-qtquick-controls-selectionrectangle.html'],
    ['TreeViewDelegate','6.3','https://doc.qt.io/qt-6/qml-qtquick-controls-treeviewdelegate.html'],
    ['WindowContainer','6.8','https://doc.qt.io/qt-6.8/qml-qtquick-windowcontainer.html'],
    ['QRhiWidget','6.7','https://doc.qt.io/qt-6/qrhiwidget.html']]){
    const row=matrix.find(r=>r.control===control);
    row.qt5={status:'—',kind:'not applicable',availability:'not-in-version',note:`不适用：此公开类型从 Qt ${since} 引入，Qt 5.15.2 不提供；不计为待验证或采集失败。`,availabilityEvidence:[{url,since}]};
    audit.push({kit:'qt5',control,classification:'版本不提供',evidence:[{url,since}]});
  }
  const paths=['include/QtMultimediaWidgets','include/QtMultimedia','lib/cmake/Qt6MultimediaWidgets','bin/Qt6MultimediaWidgets.dll','bin/Qt6Multimedia.dll','qml/QtMultimedia'];
  const checks=paths.map(p=>({path:root6+'/'+p,exists:fs.existsSync(root6+'/'+p)}));
  const url='https://doc.qt.io/qt-6.8/qvideowidget.html';
  matrix.find(r=>r.control==='QVideoWidget').qt6.availabilityEvidence=[{url},...checks];
  audit.push({kit:'qt6',control:'QVideoWidget',classification:'视频暂不纳入支持范围',evidence:[{url},...checks]});
  return audit;
};
