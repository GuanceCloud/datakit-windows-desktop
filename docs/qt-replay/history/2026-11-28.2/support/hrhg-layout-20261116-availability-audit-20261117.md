# “本机目录未收录”9 项核查

结论：这是报告的扫描范围与状态表达问题，不是浏览器未刷新导致的显示问题。此前将“扫描未命中”统一写成“此版本本机目录未收录”，混淆了已安装但未扫描、版本不提供、缺可选模块三种情况。

| 版本 | 控件 | 核查结果 | 修正后的标记 |
|---|---|---|---|
| Qt 5 | DayOfWeekRow | Qt.labs.calendar 1.0 本机已安装，原扫描未覆盖 | ⚠️ 尚无视觉配对 |
| Qt 5 | MonthGrid | Qt.labs.calendar 1.0 本机已安装，原扫描未覆盖 | ⚠️ 尚无视觉配对 |
| Qt 5 | WeekNumberColumn | Qt.labs.calendar 1.0 本机已安装，原扫描未覆盖 | ⚠️ 尚无视觉配对 |
| Qt 5 | TreeView | QtQuick.Controls 1 本机已安装；与 Qt 6 的 QtQuick.TreeView 是不同实现 | ⚠️ 旧版实现尚未视觉验证 |
| Qt 5 | SelectionRectangle | Qt 6.2 才引入 | — 不适用 |
| Qt 5 | TreeViewDelegate | Qt 6.3 才引入 | — 不适用 |
| Qt 5 | WindowContainer | Qt 6.8 才引入 | — 不适用 |
| Qt 5 | QRhiWidget | Qt 6.7 才引入 | — 不适用 |
| Qt 6 | QVideoWidget | Qt 6.8 提供，但本机套件缺 QtMultimedia/QtMultimediaWidgets | 暂不支持，排除于覆盖统计和回归清单 |

Qt 5 的日历模块注册由本机 `D:/Dev/Qt/5.15.2/msvc2019_64/qml/Qt/labs/calendar/qmldir` 明确列出；对应三个 QML 文件存在。旧版 TreeView 文件位于 `qml/QtQuick/Controls/TreeView.qml`。文件路径和 SHA256 已写入验收 JSON 的 `availabilityAudit`，模块限定名也写入逐控件说明。

Qt 6.8.3 本机多媒体头文件目录、CMake 包、DLL 和 QML 模块目录均不存在，检查路径也保存在 `availabilityAudit`。官方 [QVideoWidget 文档](https://doc.qt.io/qt-6.8/qvideowidget.html)明确提供 Qt6::MultimediaWidgets，因此不能据本机缺模块判 Qt 6 无此控件。

版本依据：[SelectionRectangle](https://doc.qt.io/qt-6.8/qml-qtquick-controls-selectionrectangle.html)、[TreeViewDelegate](https://doc.qt.io/qt-6/qml-qtquick-controls-treeviewdelegate.html)、[WindowContainer](https://doc.qt.io/qt-6.8/qml-qtquick-windowcontainer.html)、[QRhiWidget](https://doc.qt.io/qt-6/qrhiwidget.html)。

11-17 历史统计为 Qt 5：✅137 / ❌18 / ⚠️6；Qt 6：✅144 / ❌18 / ⚠️3。通过和缺失结论未变。9 项待验证 = 4 项原生打印对话框 + 4 项漏列的 Qt 5 实现 + 1 项 Qt 6 缺模块。4 项版本不适用不计入待验证。

11-18 已复核界面归属，两种 Windows 原生对话框在两个版本均排除。11-18 全部补测后，Qt 5 ✅141 / ❌18 / ⚠️0，Qt 6 ✅144 / ❌19 / ⚠️0。

现有 312 项样例记录。原安装目录仍缺多媒体组件，本轮从 Qt 官方分发包提取匹配的 Qt 6.8.3 x64 MSVC 组件，在工作树中播放测试视频并取得配对图。
