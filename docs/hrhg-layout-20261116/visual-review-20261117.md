# Qt 5 / Qt 6 扩展视觉验收

标准：主要内容有对应可见元素即通过，外观差异仅备注。目录含状态变体与组合样例，不等于所有可选 Qt 模块。

| 版本 | ✅ | ❌ | ⚠️ |
|---|---:|---:|---:|
| qt5 | 158 | 0 | 0 |
| qt6 | 162 | 0 | 0 |

新增 129 项尝试，126 项有配对视觉证据；Qt 5 和 Qt 6 各排除两项 Windows 原生对话框，原生窗口回放证据单独保留。目录核查发现的 4 项 Qt 5 控件均已于 11-18 补测通过，两版 QVideoWidget 均归入“暂不支持”，历史视频配对图单列保存。

[图片验收页](visual-review-20261117.html) · [逐控件目录](control-inventory-20261117.csv) · [人工回归说明](extended-regression-20261117.md)

## Image 真实照片专项 · 2026-11-27

QtAcceptance 的两个 QML 入口均使用允许图片的隐私设置。左侧通过 file URL 读取火箭发射 JPEG，右侧通过 HTTPS 加载宇航员肖像 PNG。将远端地址改为拒绝连接的本机 HTTP 地址后，检查左图能否继续显示。

两个版本的两个入口均通过照片内容检查。加载成功时，Qt 原图与本地回放里均可辨认左侧火箭和右侧宇航员。远端请求失败时，右侧为空，左侧火箭仍可见。

配对图左栏为同次 Qt 窗口截图，右栏为 Web Console 转换器在本地渲染 SDK 采集 JSON 的结果，两栏截取相同的照片区域。验收范围为本地采集与静态回放。

| Qt 版本 | 入口 | 两张照片加载成功 | 远端失败、本地仍可见 |
|---|---|---|---|
| 5.15.2 | 控件目录 · Image-photos | [对照图](image-photos-20261127/qt5-ready-catalog-pair.png) · [采集 JSON](image-photos-20261127/qt5-ready-catalog.json) · [日志](image-photos-20261127/qt5-ready.log) | [对照图](image-photos-20261127/qt5-failed-catalog-pair.png) · [采集 JSON](image-photos-20261127/qt5-failed-catalog.json) · [日志](image-photos-20261127/qt5-failed.log) |
| 5.15.2 | 独立 Qt Quick 窗口 | [对照图](image-photos-20261127/qt5-ready-window-pair.png) · [采集 JSON](image-photos-20261127/qt5-ready-window.json) · [日志](image-photos-20261127/qt5-ready.log) | [对照图](image-photos-20261127/qt5-failed-window-pair.png) · [采集 JSON](image-photos-20261127/qt5-failed-window.json) · [日志](image-photos-20261127/qt5-failed.log) |
| 6.8.3 | 控件目录 · Image-photos | [对照图](image-photos-20261127/qt6-ready-catalog-pair.png) · [采集 JSON](image-photos-20261127/qt6-ready-catalog.json) · [日志](image-photos-20261127/qt6-ready.log) | [对照图](image-photos-20261127/qt6-failed-catalog-pair.png) · [采集 JSON](image-photos-20261127/qt6-failed-catalog.json) · [日志](image-photos-20261127/qt6-failed.log) |
| 6.8.3 | 独立 Qt Quick 窗口 | [对照图](image-photos-20261127/qt6-ready-window-pair.png) · [采集 JSON](image-photos-20261127/qt6-ready-window.json) · [日志](image-photos-20261127/qt6-ready.log) | [对照图](image-photos-20261127/qt6-failed-window-pair.png) · [采集 JSON](image-photos-20261127/qt6-failed-window.json) · [日志](image-photos-20261127/qt6-failed.log) |

控件目录另有两项文字显示差异。Qt 5 的状态文字在回放中有重影。Qt 6 的状态文字为白色，在本轮目录的白色背景上不可见，采集 JSON 中仍能读到 Ready 或 Failed。独立 Qt Quick 窗口的状态文字可辨认。

## 逐控件记录

| 版本 | 框架 | 控件 | 判定 | 观察 | 证据 |
|---|---|---|:---:|---|---|
| 5.15.2 | widgets | QLabel | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QLabel.png) |
| 5.15.2 | widgets | QLabel-rich | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QLabel-rich.png) |
| 5.15.2 | widgets | QPushButton | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QPushButton.png) |
| 5.15.2 | widgets | QToolButton | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QToolButton.png) |
| 5.15.2 | widgets | QCheckBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QCheckBox.png) |
| 5.15.2 | widgets | QCheckBox-partial | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QCheckBox-partial.png) |
| 5.15.2 | widgets | QRadioButton | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QRadioButton.png) |
| 5.15.2 | widgets | QLineEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QLineEdit.png) |
| 5.15.2 | widgets | QLineEdit-password | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QLineEdit-password.png) |
| 5.15.2 | widgets | QTextEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QTextEdit.png) |
| 5.15.2 | widgets | QPlainTextEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QPlainTextEdit.png) |
| 5.15.2 | widgets | QTextBrowser | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QTextBrowser.png) |
| 5.15.2 | widgets | QComboBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QComboBox.png) |
| 5.15.2 | widgets | QComboBox-editable | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QComboBox-editable.png) |
| 5.15.2 | widgets | QSpinBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QSpinBox.png) |
| 5.15.2 | widgets | QDoubleSpinBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QDoubleSpinBox.png) |
| 5.15.2 | widgets | QDateEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QDateEdit.png) |
| 5.15.2 | widgets | QTimeEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QTimeEdit.png) |
| 5.15.2 | widgets | QDateTimeEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QDateTimeEdit.png) |
| 5.15.2 | widgets | QProgressBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QProgressBar.png) |
| 5.15.2 | widgets | QSlider | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QSlider.png) |
| 5.15.2 | widgets | QScrollBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QScrollBar.png) |
| 5.15.2 | widgets | QDial | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QDial.png) |
| 5.15.2 | widgets | QLCDNumber | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QLCDNumber.png) |
| 5.15.2 | widgets | QGroupBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QGroupBox.png) |
| 5.15.2 | widgets | QTabWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QTabWidget.png) |
| 5.15.2 | widgets | QToolBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QToolBox.png) |
| 5.15.2 | widgets | QMenuBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QMenuBar.png) |
| 5.15.2 | widgets | QMenu | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QMenu.png) |
| 5.15.2 | widgets | QListWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QListWidget.png) |
| 5.15.2 | widgets | QListView | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QListView.png) |
| 5.15.2 | widgets | QListView-icons | ✅ | 网格条目文字已出现；样例没有实际图标，图标不在本次验收范围。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QListView-icons.png) |
| 5.15.2 | widgets | QTableWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QTableWidget.png) |
| 5.15.2 | widgets | QTableView | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QTableView.png) |
| 5.15.2 | widgets | QTreeWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QTreeWidget.png) |
| 5.15.2 | widgets | QTreeView | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QTreeView.png) |
| 5.15.2 | widgets | QCalendarWidget | ✅ | 月份、年份、日期网格与选中日期已出现；图片占位和主题差异为备注。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QCalendarWidget.png) |
| 5.15.2 | widgets | QDialogButtonBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QDialogButtonBox.png) |
| 5.15.2 | widgets | QStatusBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QStatusBar.png) |
| 5.15.2 | widgets | QScrollArea | ✅ | 可见的滚动容器、横纵滚动条已有对应元素；原图正文不可见，不对未显示正文作结论。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QScrollArea.png) |
| 5.15.2 | widgets | QSplitter | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QSplitter.png) |
| 5.15.2 | widgets | QStackedWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QStackedWidget.png) |
| 5.15.2 | widgets | QFrame | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/widgets-QFrame.png) |
| 5.15.2 | widgets | QGraphicsView | ✅ | 视口中的 Graphics text 与原图位置相符。含代理控件或受保护图元时按占位处理。 | [配对图](../../.build/graphics-20261119/qt5/QGraphicsView/allow/pair/widgets-QGraphicsView.png) |
| 5.15.2 | qml | Text | ✅ | 正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Text.png) |
| 5.15.2 | qml | Text-rich | ✅ | 正文已出现；粗体/斜体差异不阻碍本轮通过。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Text-rich.png) |
| 5.15.2 | qml | Rectangle | ✅ | 矩形、填充及边框已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Rectangle.png) |
| 5.15.2 | qml | Button | ✅ | 按钮文字及对应区域已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Button.png) |
| 5.15.2 | qml | RoundButton | ✅ | 加号与圆形按钮区域已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-RoundButton.png) |
| 5.15.2 | qml | ToolButton | ✅ | 按钮正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-ToolButton.png) |
| 5.15.2 | qml | CheckBox | ✅ | 正文及勾选标记已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-CheckBox.png) |
| 5.15.2 | qml | RadioButton | ✅ | 正文及单选标记已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-RadioButton.png) |
| 5.15.2 | qml | Switch | ✅ | 正文、轨道及滑块已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Switch.png) |
| 5.15.2 | qml | TextField | ✅ | 编辑正文及对应区域已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-TextField.png) |
| 5.15.2 | qml | TextArea | ✅ | 两行正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-TextArea.png) |
| 5.15.2 | qml | Label | ✅ | 正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Label.png) |
| 5.15.2 | qml | ComboBox | ✅ | 当前项及对应区域已出现；Qt 5 箭头为图片占位，保留为备注。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-ComboBox.png) |
| 5.15.2 | qml | SpinBox | ✅ | 数值及增减按钮区域已出现；具体符号和布局差异为备注。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-SpinBox.png) |
| 5.15.2 | qml | Slider | ✅ | 轨道及滑块已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Slider.png) |
| 5.15.2 | qml | RangeSlider | ✅ | 轨道与两个滑块已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-RangeSlider.png) |
| 5.15.2 | qml | ProgressBar | ✅ | 轨道及进度填充已出现；形态和颜色差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-ProgressBar.png) |
| 5.15.2 | qml | BusyIndicator | ✅ | 运行时十个圆点组成忙碌环，停止后消失。回放使用固定高亮位置。 | [配对图](../../.build/qt5-busy-20261118/running/pair/qml-BusyIndicator.png) |
| 5.15.2 | qml | Dial | ✅ | 圆盘及数值指示点已出现；渐变和指针形态不作为通过条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Dial.png) |
| 5.15.2 | qml | ScrollBar | ✅ | 滚动滑块已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-ScrollBar.png) |
| 5.15.2 | qml | ScrollIndicator | ✅ | 滚动指示条已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-ScrollIndicator.png) |
| 5.15.2 | qml | PageIndicator | ✅ | 多个圆点及当前项区分已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-PageIndicator.png) |
| 5.15.2 | qml | GroupBox | ✅ | 标题及内容已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-GroupBox.png) |
| 5.15.2 | qml | Frame | ✅ | 内容与外框已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Frame.png) |
| 5.15.2 | qml | Pane | ✅ | 内容已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Pane.png) |
| 5.15.2 | qml | TabBar | ✅ | 两个页签文字和对应区域已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-TabBar.png) |
| 5.15.2 | qml | ToolBar | ✅ | Open/Save 与分隔元素已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-ToolBar.png) |
| 5.15.2 | qml | DialogButtonBox | ✅ | OK/Cancel 按钮已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-DialogButtonBox.png) |
| 5.15.2 | qml | ItemDelegate | ✅ | 条目正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-ItemDelegate.png) |
| 5.15.2 | qml | CheckDelegate | ✅ | 条目正文与勾选标记已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-CheckDelegate.png) |
| 5.15.2 | qml | RadioDelegate | ✅ | 条目正文与单选标记已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-RadioDelegate.png) |
| 5.15.2 | qml | SwitchDelegate | ✅ | 条目正文与开关已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-SwitchDelegate.png) |
| 5.15.2 | qml | SwipeDelegate | ✅ | 条目正文已出现；本轮不验证滑动交互。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-SwipeDelegate.png) |
| 5.15.2 | qml | DelayButton | ✅ | 按钮正文及对应区域已出现；不验证按住动画或进度环。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-DelayButton.png) |
| 5.15.2 | qml | Tumbler | ✅ | One/Two/Three 已出现；淡色文字原图也较淡，不据此判缺失。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Tumbler.png) |
| 5.15.2 | qml | ListView | ✅ | 三个条目正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-ListView.png) |
| 5.15.2 | qml | GridView | ✅ | 三个网格条目正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-GridView.png) |
| 5.15.2 | qml | StackView | ✅ | 当前页面正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-StackView.png) |
| 5.15.2 | qml | SwipeView | ✅ | 原图中的两页正文均有对应；本轮不验证翻页。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-SwipeView.png) |
| 5.15.2 | qml | ScrollView | ✅ | 可见正文已出现；本轮不验证滚动过程。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-ScrollView.png) |
| 5.15.2 | qml | Menu | ✅ | 菜单项正文和分隔线已出现；内嵌弹出样例。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Menu.png) |
| 5.15.2 | qml | Popup | ✅ | 弹出内容及对应区域已出现；内嵌样例。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Popup.png) |
| 5.15.2 | qml | Dialog | ✅ | 标题、正文、OK/Cancel 均已出现；内嵌样例。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-Dialog.png) |
| 5.15.2 | qml | ToolTip | ✅ | 提示正文及对应区域已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt5/qml-ToolTip.png) |
| 5.15.2 | qml | Canvas | ✅ | 允许文字与图片时，蓝色矩形出现在对应位置；图片遮罩时回放只显示 Canvas 占位。 | [配对图](../../.build/canvas-20261118/qt5/allow/pair/qml-Canvas.png) |
| 6.8.3 | widgets | QLabel | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QLabel.png) |
| 6.8.3 | widgets | QLabel-rich | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QLabel-rich.png) |
| 6.8.3 | widgets | QPushButton | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QPushButton.png) |
| 6.8.3 | widgets | QToolButton | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QToolButton.png) |
| 6.8.3 | widgets | QCheckBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QCheckBox.png) |
| 6.8.3 | widgets | QCheckBox-partial | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QCheckBox-partial.png) |
| 6.8.3 | widgets | QRadioButton | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QRadioButton.png) |
| 6.8.3 | widgets | QLineEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QLineEdit.png) |
| 6.8.3 | widgets | QLineEdit-password | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QLineEdit-password.png) |
| 6.8.3 | widgets | QTextEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QTextEdit.png) |
| 6.8.3 | widgets | QPlainTextEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QPlainTextEdit.png) |
| 6.8.3 | widgets | QTextBrowser | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QTextBrowser.png) |
| 6.8.3 | widgets | QComboBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QComboBox.png) |
| 6.8.3 | widgets | QComboBox-editable | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QComboBox-editable.png) |
| 6.8.3 | widgets | QSpinBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QSpinBox.png) |
| 6.8.3 | widgets | QDoubleSpinBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QDoubleSpinBox.png) |
| 6.8.3 | widgets | QDateEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QDateEdit.png) |
| 6.8.3 | widgets | QTimeEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QTimeEdit.png) |
| 6.8.3 | widgets | QDateTimeEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QDateTimeEdit.png) |
| 6.8.3 | widgets | QProgressBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QProgressBar.png) |
| 6.8.3 | widgets | QSlider | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QSlider.png) |
| 6.8.3 | widgets | QScrollBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QScrollBar.png) |
| 6.8.3 | widgets | QDial | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QDial.png) |
| 6.8.3 | widgets | QLCDNumber | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QLCDNumber.png) |
| 6.8.3 | widgets | QGroupBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QGroupBox.png) |
| 6.8.3 | widgets | QTabWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QTabWidget.png) |
| 6.8.3 | widgets | QToolBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QToolBox.png) |
| 6.8.3 | widgets | QMenuBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QMenuBar.png) |
| 6.8.3 | widgets | QMenu | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QMenu.png) |
| 6.8.3 | widgets | QListWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QListWidget.png) |
| 6.8.3 | widgets | QListView | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QListView.png) |
| 6.8.3 | widgets | QListView-icons | ✅ | 网格条目文字已出现；样例没有实际图标，图标不在本次验收范围。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QListView-icons.png) |
| 6.8.3 | widgets | QTableWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QTableWidget.png) |
| 6.8.3 | widgets | QTableView | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QTableView.png) |
| 6.8.3 | widgets | QTreeWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QTreeWidget.png) |
| 6.8.3 | widgets | QTreeView | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QTreeView.png) |
| 6.8.3 | widgets | QCalendarWidget | ✅ | 月份、年份、日期网格与选中日期已出现；图片占位和主题差异为备注。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QCalendarWidget.png) |
| 6.8.3 | widgets | QDialogButtonBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QDialogButtonBox.png) |
| 6.8.3 | widgets | QStatusBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QStatusBar.png) |
| 6.8.3 | widgets | QScrollArea | ✅ | 可见的滚动容器、横纵滚动条已有对应元素；原图正文不可见，不对未显示正文作结论。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QScrollArea.png) |
| 6.8.3 | widgets | QSplitter | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QSplitter.png) |
| 6.8.3 | widgets | QStackedWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QStackedWidget.png) |
| 6.8.3 | widgets | QFrame | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/widgets-QFrame.png) |
| 6.8.3 | widgets | QGraphicsView | ✅ | 视口中的 Graphics text 与原图位置相符。含代理控件或受保护图元时按占位处理。 | [配对图](../../.build/graphics-20261119/qt6/QGraphicsView/allow/pair/widgets-QGraphicsView.png) |
| 6.8.3 | qml | Text | ✅ | 正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Text.png) |
| 6.8.3 | qml | Text-rich | ✅ | 正文已出现；粗体/斜体差异不阻碍本轮通过。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Text-rich.png) |
| 6.8.3 | qml | Rectangle | ✅ | 矩形、填充及边框已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Rectangle.png) |
| 6.8.3 | qml | Button | ✅ | 按钮文字及对应区域已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Button.png) |
| 6.8.3 | qml | RoundButton | ✅ | 加号与圆形按钮区域已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-RoundButton.png) |
| 6.8.3 | qml | ToolButton | ✅ | 按钮正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-ToolButton.png) |
| 6.8.3 | qml | CheckBox | ✅ | 正文及勾选标记已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-CheckBox.png) |
| 6.8.3 | qml | RadioButton | ✅ | 正文及单选标记已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-RadioButton.png) |
| 6.8.3 | qml | Switch | ✅ | 正文、轨道及滑块已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Switch.png) |
| 6.8.3 | qml | TextField | ✅ | 编辑正文及对应区域已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-TextField.png) |
| 6.8.3 | qml | TextArea | ✅ | 两行正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-TextArea.png) |
| 6.8.3 | qml | Label | ✅ | 正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Label.png) |
| 6.8.3 | qml | ComboBox | ✅ | 当前项及对应区域已出现；Qt 5 箭头为图片占位，保留为备注。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-ComboBox.png) |
| 6.8.3 | qml | SpinBox | ✅ | 数值及增减按钮区域已出现；具体符号和布局差异为备注。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-SpinBox.png) |
| 6.8.3 | qml | Slider | ✅ | 轨道及滑块已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Slider.png) |
| 6.8.3 | qml | RangeSlider | ✅ | 轨道与两个滑块已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-RangeSlider.png) |
| 6.8.3 | qml | ProgressBar | ✅ | 轨道及进度填充已出现；形态和颜色差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-ProgressBar.png) |
| 6.8.3 | qml | BusyIndicator | ✅ | 对应位置已生成黑色方块，按用户“有对应元素即通过”标准通过；圆环形态与旋转动画未还原，仅记备注。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-BusyIndicator.png) |
| 6.8.3 | qml | Dial | ✅ | 圆盘及数值指示点已出现；渐变和指针形态不作为通过条件。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Dial.png) |
| 6.8.3 | qml | ScrollBar | ✅ | 滚动滑块已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-ScrollBar.png) |
| 6.8.3 | qml | ScrollIndicator | ✅ | 滚动指示条已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-ScrollIndicator.png) |
| 6.8.3 | qml | PageIndicator | ✅ | 多个圆点及当前项区分已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-PageIndicator.png) |
| 6.8.3 | qml | GroupBox | ✅ | 标题及内容已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-GroupBox.png) |
| 6.8.3 | qml | Frame | ✅ | 内容与外框已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Frame.png) |
| 6.8.3 | qml | Pane | ✅ | 内容已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Pane.png) |
| 6.8.3 | qml | TabBar | ✅ | 两个页签文字和对应区域已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-TabBar.png) |
| 6.8.3 | qml | ToolBar | ✅ | Open/Save 与分隔元素已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-ToolBar.png) |
| 6.8.3 | qml | DialogButtonBox | ✅ | OK/Cancel 按钮已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-DialogButtonBox.png) |
| 6.8.3 | qml | ItemDelegate | ✅ | 条目正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-ItemDelegate.png) |
| 6.8.3 | qml | CheckDelegate | ✅ | 条目正文与勾选标记已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-CheckDelegate.png) |
| 6.8.3 | qml | RadioDelegate | ✅ | 条目正文与单选标记已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-RadioDelegate.png) |
| 6.8.3 | qml | SwitchDelegate | ✅ | 条目正文与开关已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-SwitchDelegate.png) |
| 6.8.3 | qml | SwipeDelegate | ✅ | 条目正文已出现；本轮不验证滑动交互。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-SwipeDelegate.png) |
| 6.8.3 | qml | DelayButton | ✅ | 按钮正文及对应区域已出现；不验证按住动画或进度环。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-DelayButton.png) |
| 6.8.3 | qml | Tumbler | ✅ | One/Two/Three 已出现；淡色文字原图也较淡，不据此判缺失。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Tumbler.png) |
| 6.8.3 | qml | ListView | ✅ | 三个条目正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-ListView.png) |
| 6.8.3 | qml | GridView | ✅ | 三个网格条目正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-GridView.png) |
| 6.8.3 | qml | StackView | ✅ | 当前页面正文已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-StackView.png) |
| 6.8.3 | qml | SwipeView | ✅ | 原图中的两页正文均有对应；本轮不验证翻页。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-SwipeView.png) |
| 6.8.3 | qml | ScrollView | ✅ | 可见正文已出现；本轮不验证滚动过程。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-ScrollView.png) |
| 6.8.3 | qml | Menu | ✅ | 菜单项正文和分隔线已出现；内嵌弹出样例。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Menu.png) |
| 6.8.3 | qml | Popup | ✅ | 弹出内容及对应区域已出现；内嵌样例。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Popup.png) |
| 6.8.3 | qml | Dialog | ✅ | 标题、正文、OK/Cancel 均已出现；内嵌样例。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-Dialog.png) |
| 6.8.3 | qml | ToolTip | ✅ | 提示正文及对应区域已出现。 | [配对图](../qt-controls-coverage-20261116/gallery-qt6/qml-ToolTip.png) |
| 6.8.3 | qml | Canvas | ✅ | 允许文字与图片时，蓝色矩形出现在对应位置；图片遮罩时回放只显示 Canvas 占位。 | [配对图](../../.build/canvas-20261118/qt6/allow/pair/qml-Canvas.png) |
| 5.15.2 | widgets | QCommandLinkButton | ✅ | 最终复采的 Next action 与箭头已生成；描述正文和排版存在差异，保留备注。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QCommandLinkButton.png) |
| 5.15.2 | widgets | QFontComboBox | ✅ | 字体名称 Arial 已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QFontComboBox.png) |
| 5.15.2 | widgets | QKeySequenceEdit | ✅ | 快捷键正文 Ctrl+Shift+K 已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QKeySequenceEdit.png) |
| 5.15.2 | widgets | QColumnView | ✅ | 父列条目与 Child column 正文已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QColumnView.png) |
| 5.15.2 | widgets | QUndoView | ✅ | 两条撤销记录正文已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QUndoView.png) |
| 5.15.2 | widgets | QDialog | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QDialog.png) |
| 5.15.2 | widgets | QColorDialog | ✅ | 颜色格、色相渐变、亮度条和当前颜色样块均可见，旁边的输入框单独映射。 | [配对图](../../.build/graphics-20261119/qt5/QColorDialog/allow/pair/widgets-QColorDialog.png) |
| 5.15.2 | widgets | QFontDialog | ✅ | 字体、样式、字号列表及预览文字已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QFontDialog.png) |
| 5.15.2 | widgets | QFileDialog | ✅ | 合成目录、sample.txt 条目、文件名和操作按钮已生成；不是用户目录内容。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QFileDialog.png) |
| 5.15.2 | widgets | QInputDialog | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QInputDialog.png) |
| 5.15.2 | widgets | QMessageBox | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QMessageBox.png) |
| 5.15.2 | widgets | QErrorMessage | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QErrorMessage.png) |
| 5.15.2 | widgets | QProgressDialog | ✅ | 任务文字、45% 进度和取消按钮已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QProgressDialog.png) |
| 5.15.2 | widgets | QWizardPage | ✅ | 当前向导页的标题/选项或正文已生成；仅判断截图可见部分。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QWizardPage.png) |
| 5.15.2 | widgets | QWizard | ✅ | 当前向导页的标题/选项或正文已生成；仅判断截图可见部分。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QWizard.png) |
| 5.15.2 | widgets | QMainWindow | ✅ | 菜单、中央内容及状态正文已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QMainWindow.png) |
| 5.15.2 | widgets | QDockWidget | ✅ | 停靠内容及按钮有对应元素；Dock title 未呈现，记为本例的内容差异。通过范围是内容容器，不代表标题完整。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QDockWidget.png) |
| 5.15.2 | widgets | QMdiArea | ✅ | 子窗口正文已有对应元素；标题栏、窗口按钮未还原，记为备注。通过范围是可见内容容器。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QMdiArea.png) |
| 5.15.2 | widgets | QMdiSubWindow | ✅ | 子窗口正文已有对应元素；标题栏、窗口按钮未还原，记为备注。通过范围是可见内容容器。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QMdiSubWindow.png) |
| 5.15.2 | widgets | QToolBar | ✅ | Open / Save 操作正文已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QToolBar.png) |
| 5.15.2 | widgets | QSplitterHandle | ✅ | 蓝色分隔手柄有对应可见元素；样例显式设置 Window 调色板蓝色以便观察。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QSplitterHandle.png) |
| 5.15.2 | widgets | QSizeGrip | ✅ | 抓手点阵在与原图相同的位置可见。 | [配对图](../../.build/graphics-20261119/qt5/QSizeGrip/allow/pair/widgets-QSizeGrip.png) |
| 5.15.2 | widgets | QRubberBand | ✅ | 矩形选区的边缘与填色可见。 | [配对图](../../.build/graphics-20261119/qt5/QRubberBand/allow/pair/widgets-QRubberBand.png) |
| 5.15.2 | widgets | QFocusFrame | ✅ | 焦点目标四周的独立外框可见。 | [配对图](../../.build/graphics-20261119/qt5/QFocusFrame/allow/pair/widgets-QFocusFrame.png) |
| 5.15.2 | widgets | QSplashScreen | ✅ | 蓝色启动图及白色 Loading fixture 提示可见。 | [配对图](../../.build/graphics-20261119/qt5/QSplashScreen/allow/pair/widgets-QSplashScreen.png) |
| 5.15.2 | widgets | QPrintDialog | — | Windows 负责绘制此原生对话框，Qt 对象自身无可验收界面，排除于 Qt 控件覆盖率。 原生窗口回放专项结论为 ❌。Windows 原生打印窗口可见打印机、方向、页数与操作按钮，回放只有空背景，缺少这些元素。 | [配对图](../../.build/native-dialog-manual/qt5-print-20261118-155811/pair/widgets-QPrintDialog.png) |
| 5.15.2 | widgets | QPageSetupDialog | — | Windows 负责绘制此原生对话框，Qt 对象自身无可验收界面，排除于 Qt 控件覆盖率。 | 无配对图 |
| 5.15.2 | widgets | QPrintPreviewWidget | ✅ | 原图与回放的白色预览页和蓝色矩形出现在相同位置。文字或图片遮罩启用时，预览区域显示占位。 | [配对图](../../.build/print-preview-20261119/qt5/QPrintPreviewWidget/allow/pair/widgets-QPrintPreviewWidget.png) |
| 5.15.2 | widgets | QPrintPreviewDialog | ✅ | 原图与回放的白色预览页和蓝色矩形出现在相同位置。文字或图片遮罩启用时，预览区域显示占位。 | [配对图](../../.build/print-preview-20261119/qt5/QPrintPreviewDialog/allow/pair/widgets-QPrintPreviewDialog.png) |
| 5.15.2 | widgets | QSvgWidget | ✅ | 矢量图绘制出的蓝底、黄色圆形可见。 | [配对图](../../.build/graphics-20261119/qt5/QSvgWidget/allow/pair/widgets-QSvgWidget.png) |
| 5.15.2 | widgets | QQuickWidget | ✅ | 嵌入的 Quick 场景按元素回放，浅蓝色背景和中央 Quick widget content 均可见。 | [配对图](../../.build/graphics-20261119/qt5/QQuickWidget/allow/pair/widgets-QQuickWidget.png) |
| 5.15.2 | widgets | QWebEngineView | ✅ | 真实页面 SDK Webview Demo 的导航、双栏与按钮在同一宿主区域可见。文字与图片按采集策略遮罩。单独使用 QWidget 静态采集时网页内容缺失。 | [配对图](../../.build/webview-20261119/qt5/replay.png) |
| 5.15.2 | widgets | QOpenGLWidget | ✅ | 蓝色绘制面及中央 OpenGL content 在同一位置可见。 | [配对图](../../.build/graphics-20261119/qt5/QOpenGLWidget/allow/pair/widgets-QOpenGLWidget.png) |
| 5.15.2 | widgets | QVideoWidget | 暂不支持 | 原图已播放蓝/橙合成视频，回放未呈现视频内容；播放器状态 Playing、videoAvailable=true。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/widgets-QVideoWidget.png) |
| 5.15.2 | qml | Item | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-Item.png) |
| 5.15.2 | qml | Row | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-Row.png) |
| 5.15.2 | qml | Column | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-Column.png) |
| 5.15.2 | qml | Grid | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-Grid.png) |
| 5.15.2 | qml | Flow | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-Flow.png) |
| 5.15.2 | qml | Flickable | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-Flickable.png) |
| 5.15.2 | qml | Flipable | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-Flipable.png) |
| 5.15.2 | qml | Page | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-Page.png) |
| 5.15.2 | qml | Drawer | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-Drawer.png) |
| 5.15.2 | qml | SplitView | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-SplitView.png) |
| 5.15.2 | qml | MenuBar | ✅ | File / Edit 或 File menu 菜单文字已有对应元素。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-MenuBar.png) |
| 5.15.2 | qml | MenuBarItem | ✅ | File / Edit 或 File menu 菜单文字已有对应元素。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-MenuBarItem.png) |
| 5.15.2 | qml | TextEdit | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-TextEdit.png) |
| 5.15.2 | qml | TextInput | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-TextInput.png) |
| 5.15.2 | qml | PathView | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-PathView.png) |
| 5.15.2 | qml | TableView | ✅ | 表格正文和对应单元格区域已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-TableView.png) |
| 5.15.2 | qml | HorizontalHeaderView | ✅ | 横向一行仅显示 record-0 至 record-3。原图与回放均呈现浅色单元格及边框。回放字号仍略小。 | [配对图](../../.build/headerview-20261120/qt5/HorizontalHeaderView/allow/pair/qml-HorizontalHeaderView.png) |
| 5.15.2 | qml | VerticalHeaderView | ✅ | 纵向一列仅显示 record-0 至 record-3。原图与回放均呈现浅色单元格及边框。回放字号仍略小。 | [配对图](../../.build/headerview-20261120/qt5/VerticalHeaderView/allow/pair/qml-VerticalHeaderView.png) |
| 5.15.2 | qml | Image | ✅ | 蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。 11-27 在控件目录及独立 Qt Quick 窗口补验真实照片。本地 JPEG 与远端 PNG 可见，远端失败后本地照片仍可见。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-Image.png) |
| 5.15.2 | qml | BorderImage | ✅ | 蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-BorderImage.png) |
| 5.15.2 | qml | AnimatedImage | ✅ | 蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-AnimatedImage.png) |
| 5.15.2 | qml | AnimatedSprite | ✅ | 当前帧的橙色精灵出现在对应位置。 | [配对图](../../.build/graphics-20261119/qt5/AnimatedSprite/allow/pair/qml-AnimatedSprite.png) |
| 5.15.2 | qml | SpriteSequence | ✅ | 当前帧的蓝色精灵出现在对应位置。 | [配对图](../../.build/graphics-20261119/qt5/SpriteSequence/allow/pair/qml-SpriteSequence.png) |
| 5.15.2 | qml | ShaderEffectSource | ✅ | Texture 正文和蓝色内容已有对应元素；位置偏移保留为备注，不阻碍本轮通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-ShaderEffectSource.png) |
| 5.15.2 | qml | ShaderEffect | ✅ | Qt 5 的蓝色着色输出、Qt 6 的蓝橙双色着色输出分别与各自原图对应。 | [配对图](../../.build/graphics-20261119/qt5/ShaderEffect/allow/pair/qml-ShaderEffect.png) |
| 5.15.2 | qml | Window | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-Window.png) |
| 5.15.2 | qml | ApplicationWindow | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt5/qml-ApplicationWindow.png) |
| 6.8.3 | widgets | QCommandLinkButton | ✅ | 最终复采的 Next action 与箭头已生成；描述正文和排版存在差异，保留备注。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QCommandLinkButton.png) |
| 6.8.3 | widgets | QFontComboBox | ✅ | 字体名称 Arial 已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QFontComboBox.png) |
| 6.8.3 | widgets | QKeySequenceEdit | ✅ | 快捷键正文 Ctrl+Shift+K 已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QKeySequenceEdit.png) |
| 6.8.3 | widgets | QColumnView | ✅ | 父列条目与 Child column 正文已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QColumnView.png) |
| 6.8.3 | widgets | QUndoView | ✅ | 两条撤销记录正文已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QUndoView.png) |
| 6.8.3 | widgets | QDialog | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QDialog.png) |
| 6.8.3 | widgets | QColorDialog | ✅ | 颜色格、色相渐变、亮度条和当前颜色样块均可见，旁边的输入框单独映射。 | [配对图](../../.build/graphics-20261119/qt6/QColorDialog/allow/pair/widgets-QColorDialog.png) |
| 6.8.3 | widgets | QFontDialog | ✅ | 字体、样式、字号列表及预览文字已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QFontDialog.png) |
| 6.8.3 | widgets | QFileDialog | ✅ | 合成目录、sample.txt 条目、文件名和操作按钮已生成；不是用户目录内容。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QFileDialog.png) |
| 6.8.3 | widgets | QInputDialog | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QInputDialog.png) |
| 6.8.3 | widgets | QMessageBox | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QMessageBox.png) |
| 6.8.3 | widgets | QErrorMessage | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QErrorMessage.png) |
| 6.8.3 | widgets | QProgressDialog | ✅ | 任务文字、45% 进度和取消按钮已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QProgressDialog.png) |
| 6.8.3 | widgets | QWizardPage | ✅ | 当前向导页的标题/选项或正文已生成；仅判断截图可见部分。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QWizardPage.png) |
| 6.8.3 | widgets | QWizard | ✅ | 当前向导页的标题/选项或正文已生成；仅判断截图可见部分。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QWizard.png) |
| 6.8.3 | widgets | QMainWindow | ✅ | 菜单、中央内容及状态正文已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QMainWindow.png) |
| 6.8.3 | widgets | QDockWidget | ✅ | 停靠内容及按钮有对应元素；Dock title 未呈现，记为本例的内容差异。通过范围是内容容器，不代表标题完整。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QDockWidget.png) |
| 6.8.3 | widgets | QMdiArea | ✅ | 子窗口正文已有对应元素；标题栏、窗口按钮未还原，记为备注。通过范围是可见内容容器。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QMdiArea.png) |
| 6.8.3 | widgets | QMdiSubWindow | ✅ | 子窗口正文已有对应元素；标题栏、窗口按钮未还原，记为备注。通过范围是可见内容容器。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QMdiSubWindow.png) |
| 6.8.3 | widgets | QToolBar | ✅ | Open / Save 操作正文已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QToolBar.png) |
| 6.8.3 | widgets | QSplitterHandle | ✅ | 蓝色分隔手柄有对应可见元素；样例显式设置 Window 调色板蓝色以便观察。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/widgets-QSplitterHandle.png) |
| 6.8.3 | widgets | QSizeGrip | ✅ | 抓手点阵在与原图相同的位置可见。 | [配对图](../../.build/graphics-20261119/qt6/QSizeGrip/allow/pair/widgets-QSizeGrip.png) |
| 6.8.3 | widgets | QRubberBand | ✅ | 矩形选区的边缘与填色可见。 | [配对图](../../.build/graphics-20261119/qt6/QRubberBand/allow/pair/widgets-QRubberBand.png) |
| 6.8.3 | widgets | QFocusFrame | ✅ | 焦点目标四周的独立外框可见。 | [配对图](../../.build/graphics-20261119/qt6/QFocusFrame/allow/pair/widgets-QFocusFrame.png) |
| 6.8.3 | widgets | QSplashScreen | ✅ | 蓝色启动图及白色 Loading fixture 提示可见。 | [配对图](../../.build/graphics-20261119/qt6/QSplashScreen/allow/pair/widgets-QSplashScreen.png) |
| 6.8.3 | widgets | QPrintDialog | — | Windows 负责绘制此原生对话框，Qt 对象自身无可验收界面，排除于 Qt 控件覆盖率。 | 无配对图 |
| 6.8.3 | widgets | QPageSetupDialog | — | Windows 负责绘制此原生对话框，Qt 对象自身无可验收界面，排除于 Qt 控件覆盖率。 | 无配对图 |
| 6.8.3 | widgets | QPrintPreviewWidget | ✅ | 原图与回放的白色预览页和蓝色矩形出现在相同位置。文字或图片遮罩启用时，预览区域显示占位。 | [配对图](../../.build/print-preview-20261119/qt6/QPrintPreviewWidget/allow/pair/widgets-QPrintPreviewWidget.png) |
| 6.8.3 | widgets | QPrintPreviewDialog | ✅ | 原图与回放的白色预览页和蓝色矩形出现在相同位置。文字或图片遮罩启用时，预览区域显示占位。 | [配对图](../../.build/print-preview-20261119/qt6/QPrintPreviewDialog/allow/pair/widgets-QPrintPreviewDialog.png) |
| 6.8.3 | widgets | QSvgWidget | ✅ | 矢量图绘制出的蓝底、黄色圆形可见。 | [配对图](../../.build/graphics-20261119/qt6/QSvgWidget/allow/pair/widgets-QSvgWidget.png) |
| 6.8.3 | widgets | QQuickWidget | ✅ | 嵌入的 Quick 场景按元素回放，浅蓝色背景和中央 Quick widget content 均可见。 | [配对图](../../.build/graphics-20261119/qt6/QQuickWidget/allow/pair/widgets-QQuickWidget.png) |
| 6.8.3 | widgets | QWebEngineView | ✅ | 真实页面 SDK Webview Demo 的导航、双栏与按钮在同一宿主区域可见。文字与图片按采集策略遮罩。单独使用 QWidget 静态采集时网页内容缺失。 | [配对图](../../.build/webview-20261119/qt6/replay.png) |
| 6.8.3 | widgets | QOpenGLWidget | ✅ | 蓝色绘制面及中央 OpenGL content 在同一位置可见。 | [配对图](../../.build/graphics-20261119/qt6/QOpenGLWidget/allow/pair/widgets-QOpenGLWidget.png) |
| 6.8.3 | widgets | QRhiWidget | ✅ | Qt 6 RHI 场景的蓝色绘制区域可见。 | [配对图](../../.build/graphics-20261119/qt6/QRhiWidget/allow/pair/widgets-QRhiWidget.png) |
| 6.8.3 | qml | Item | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-Item.png) |
| 6.8.3 | qml | Row | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-Row.png) |
| 6.8.3 | qml | Column | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-Column.png) |
| 6.8.3 | qml | Grid | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-Grid.png) |
| 6.8.3 | qml | Flow | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-Flow.png) |
| 6.8.3 | qml | Flickable | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-Flickable.png) |
| 6.8.3 | qml | Flipable | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-Flipable.png) |
| 6.8.3 | qml | Page | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-Page.png) |
| 6.8.3 | qml | Drawer | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-Drawer.png) |
| 6.8.3 | qml | SplitView | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-SplitView.png) |
| 6.8.3 | qml | MenuBar | ✅ | File / Edit 或 File menu 菜单文字已有对应元素。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-MenuBar.png) |
| 6.8.3 | qml | MenuBarItem | ✅ | File / Edit 或 File menu 菜单文字已有对应元素。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-MenuBarItem.png) |
| 6.8.3 | qml | TextEdit | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-TextEdit.png) |
| 6.8.3 | qml | TextInput | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-TextInput.png) |
| 6.8.3 | qml | PathView | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-PathView.png) |
| 6.8.3 | qml | TableView | ✅ | 表格正文和对应单元格区域已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-TableView.png) |
| 6.8.3 | qml | HorizontalHeaderView | ✅ | 横向一行仅显示 record-0 至 record-3。原图与回放均呈现深色渐变背景。回放字号仍略小。 | [配对图](../../.build/headerview-20261120/qt6/HorizontalHeaderView/allow/pair/qml-HorizontalHeaderView.png) |
| 6.8.3 | qml | VerticalHeaderView | ✅ | 纵向一列仅显示 record-0 至 record-3。原图与回放均呈现深色渐变背景。回放字号仍略小。 | [配对图](../../.build/headerview-20261120/qt6/VerticalHeaderView/allow/pair/qml-VerticalHeaderView.png) |
| 6.8.3 | qml | Image | ✅ | 蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。 11-27 在控件目录及独立 Qt Quick 窗口补验真实照片。本地 JPEG 与远端 PNG 可见，远端失败后本地照片仍可见。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-Image.png) |
| 6.8.3 | qml | BorderImage | ✅ | 蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-BorderImage.png) |
| 6.8.3 | qml | AnimatedImage | ✅ | 蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-AnimatedImage.png) |
| 6.8.3 | qml | AnimatedSprite | ✅ | 当前帧的橙色精灵出现在对应位置。 | [配对图](../../.build/graphics-20261119/qt6/AnimatedSprite/allow/pair/qml-AnimatedSprite.png) |
| 6.8.3 | qml | SpriteSequence | ✅ | 当前帧的蓝色精灵出现在对应位置。 | [配对图](../../.build/graphics-20261119/qt6/SpriteSequence/allow/pair/qml-SpriteSequence.png) |
| 6.8.3 | qml | ShaderEffectSource | ✅ | Texture 正文和蓝色内容已有对应元素；位置偏移保留为备注，不阻碍本轮通过。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-ShaderEffectSource.png) |
| 6.8.3 | qml | ShaderEffect | ✅ | Qt 5 的蓝色着色输出、Qt 6 的蓝橙双色着色输出分别与各自原图对应。 | [配对图](../../.build/graphics-20261119/qt6/ShaderEffect/allow/pair/qml-ShaderEffect.png) |
| 6.8.3 | qml | DayOfWeekRow | ✅ | 星期、周数或日期网格文字已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-DayOfWeekRow.png) |
| 6.8.3 | qml | WeekNumberColumn | ✅ | 星期、周数或日期网格文字已生成。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-WeekNumberColumn.png) |
| 6.8.3 | qml | MonthGrid | ✅ | 原图和回放均只显示 1–30 日，网格上方没有年月标题。 | [配对图](../../.build/monthgrid-20261120/qt6/MonthGrid/allow/pair/qml-MonthGrid.png) |
| 6.8.3 | qml | TreeView | ✅ | 树条目和展开指示区域已有对应元素；本轮不判断全部树层级与交互。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-TreeView.png) |
| 6.8.3 | qml | TreeViewDelegate | ✅ | 可见树行的文字与展开指示在回放中有对应元素，字号和指示图形有差异。 | [配对图](../../.build/qt-cross-review-20261118/TreeViewDelegate/pair/qml-TreeViewDelegate.png) |
| 6.8.3 | qml | SelectionRectangle | ✅ | 拖选后蓝色选区和左上、右下两个手柄在原图与回放中均可见。 | [配对图](../../.build/qt-cross-review-20261118/SelectionRectangle/pair/qml-SelectionRectangle.png) |
| 6.8.3 | qml | WindowContainer | ✅ | 嵌入的 QQuickWindow 在父窗口对应位置呈现浅蓝背景及 Embedded window 正文。 | [配对图](../../.build/graphics-20261119/qt6/WindowContainer/allow/pair/qml-WindowContainer.png) |
| 6.8.3 | qml | Window | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-Window.png) |
| 6.8.3 | qml | ApplicationWindow | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../qt-controls-coverage-20261117/gallery-qt6/qml-ApplicationWindow.png) |
| 5.15.2 | qml | DayOfWeekRow | ✅ | Sun 到 Sat 七个标签均可见，回放字号略小。 | [配对图](../../.build/qt5-dayofweek-20261118/pair/qml-DayOfWeekRow.png) |
| 5.15.2 | qml | MonthGrid | ✅ | 原图和回放均只显示 1–30 日，网格上方没有年月标题。 | [配对图](../../.build/monthgrid-20261120/qt5/MonthGrid/allow/pair/qml-MonthGrid.png) |
| 5.15.2 | qml | WeekNumberColumn | ✅ | 六行周数 43–48 在原图与回放中均按序可见。 | [配对图](../../.build/legacy-20261118/WeekNumberColumn/pair/qml-WeekNumberColumn.png) |
| 6.8.3 | widgets | QVideoWidget | 暂不支持 | 播放到 1.6 秒时原图有蓝橙画面，SDK 只生成三个形状，回放没有视频帧。原安装缺模块，实测使用工作树内相同版本组件。 | [配对图](../../.build/legacy-20261118/QVideoWidget-screen/pair/widgets-QVideoWidget.png) |
| 5.15.2 | qml | TreeView | ✅ | 展开后五行文字各显示一次，Tree child、record-2 的交替行底色可见。文字遮罩下五行原文均不可见。展开箭头仍缺失。 | [配对图](../../.build/treeview-20261120/qt5/TreeView/allow/pair/qml-TreeView.png) |