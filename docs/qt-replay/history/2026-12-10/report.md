# Qt 5 / Qt 6 扩展视觉验收

[2026-12-10 浮窗事件关联验收](support/hrhg-20261210-findings.md)。5 个浮窗场景的 View、Action、Log 关联已修复。Qt 5.15.2 和 Qt 6.8.3 的 21 个场景均通过关联检查，两个版本的 193 条视觉检查均有 24 条失败。

[2026-12-04 好人好股模拟终端 · 四张行情图与五个报表区域恢复，35 条自绘检查通过。全套 193 条检查，24 条失败。](support/hrhg-20261204-check.html) · [逐项检查](support/hrhg-20261204-check.md) · [修复前后及实传收据](support/hrhg-20261204-findings.md)

[Privacy mask 隐私设置对照](support/privacy-mask.html) · Qt 5.15.2 与 6.8.3 的 Widgets、QML 各有 14 组，共 56 组。包含文本、图片、点击位置、整块控件隐藏、SDK 默认设置，以及只给一个普通输入框打码的编辑前后对照。 [查看单个输入框编辑前后对比](support/privacy-mask.html#singleInput)

标准：主要内容有对应可见元素即通过，外观差异仅备注。目录含状态变体与组合样例，不等于所有可选 Qt 模块。

| 版本 | ✅ | ❌ | ⚠️ |
|---|---:|---:|---:|
| qt5 | 158 | 0 | 0 |
| qt6 | 162 | 0 | 0 |

新增 129 项尝试，126 项有配对视觉证据；Qt 5 和 Qt 6 各排除两项 Windows 原生对话框，原生窗口回放证据单独保留。目录核查发现的 4 项 Qt 5 控件均已于 11-18 补测通过，两版 QVideoWidget 均归入“暂不支持”，历史视频配对图单列保存。

[图片验收页](index.html) · [逐控件目录](inventory.csv) · [人工回归说明](support/hrhg-layout-20261116-extended-regression-20261117.md)

## Image 真实照片专项 · 2026-11-27

QtAcceptance 的两个 QML 入口均使用允许图片的隐私设置。左侧通过 file URL 读取火箭发射 JPEG，右侧通过 HTTPS 加载宇航员肖像 PNG。将远端地址改为拒绝连接的本机 HTTP 地址后，检查左图能否继续显示。

两个版本的两个入口均通过照片内容检查。加载成功时，Qt 原图与本地回放里均可辨认左侧火箭和右侧宇航员。远端请求失败时，右侧为空，左侧火箭仍可见。

配对图左栏为同次 Qt 窗口截图，右栏为 Web Console 转换器在本地渲染 SDK 采集 JSON 的结果，两栏截取相同的照片区域。验收范围为本地采集与静态回放。

| Qt 版本 | 入口 | 两张照片加载成功 | 远端失败、本地仍可见 |
|---|---|---|---|
| 5.15.2 | 控件目录 · Image-photos | [对照图](../../evidence/2d/2d754cd2151ee82fc938e2f77ae4fb1454fffc6735feadea667aca6e6d7ad17b.png) · [采集 JSON](../../evidence/56/56050c3dfea6d56faee82745acd774b6d0a9d032bfd1a89ba7b65677c4aa4798.json) · [日志](../../evidence/ab/abf57cf014dcb089f9556cdbbe3abd2490e151035f1ae3fda10fec80d79aff2e.log) | [对照图](../../evidence/d9/d948c05c6b00d294196c5b48a34e5c2a26b655f0ea2e9b5ac73678f889c8c674.png) · [采集 JSON](../../evidence/a3/a3ca2ed1531fd68b766429da59e83f00d5103cd0267fab5334f17cbd1ea40c39.json) · [日志](../../evidence/0b/0b1270bc916c5b012b3bd0e84d19ae69e627a7325069df41b3240cb008c51472.log) |
| 5.15.2 | 独立 Qt Quick 窗口 | [对照图](../../evidence/7d/7da92c208d78afd4a33f17a95375bae9f1982347b24e18fdaa1ca6de85b802f8.png) · [采集 JSON](../../evidence/25/2512b04498f4e1431936427c65723e2e9f37eea2c57c5bc6cfd1625bed8e4dfb.json) · [日志](../../evidence/ab/abf57cf014dcb089f9556cdbbe3abd2490e151035f1ae3fda10fec80d79aff2e.log) | [对照图](../../evidence/98/985e73dedd0204dbb7ce2d92b2db9cb5d36319580d0e93a55ac152a964cf6392.png) · [采集 JSON](../../evidence/97/97f1875fd4a224ebb21752aeaa9548d25cc7dacf824f88c41542ff3d263fde25.json) · [日志](../../evidence/0b/0b1270bc916c5b012b3bd0e84d19ae69e627a7325069df41b3240cb008c51472.log) |
| 6.8.3 | 控件目录 · Image-photos | [对照图](../../evidence/f2/f28f8bfd893b6e91d93d966356d9fa5a32f48524453d450f220ca8779cb982b0.png) · [采集 JSON](../../evidence/05/05c3612677910fde06a06348ae2d0ac2203130ed1bd55d502323c029ff71b4cc.json) · [日志](../../evidence/98/98ac4a631ebc7e2c895215707f4942de767d25503df6bcc1b21b811d20277549.log) | [对照图](../../evidence/7c/7c09bca6637775b4b87ce2de9bbdd09120d178a91f8bd7bcf7c4f0c8b410d21c.png) · [采集 JSON](../../evidence/bd/bd1c0b12da20dc43483242c5bea4c0743e29937935c4e0d983e345348993bee7.json) · [日志](../../evidence/e0/e03883323673556a144f18723853c2345b30963a9bd41efe2c0655ac8318b4af.log) |
| 6.8.3 | 独立 Qt Quick 窗口 | [对照图](../../evidence/a4/a45e87cb8ce4bb33b1bf6c8973b91ca889afb0633ec773943d8c2e71088ae085.png) · [采集 JSON](../../evidence/85/8546c1e692fa0e92a0e95da7f8abaaa9cde4e285486be29c9bcba75da374b66a.json) · [日志](../../evidence/98/98ac4a631ebc7e2c895215707f4942de767d25503df6bcc1b21b811d20277549.log) | [对照图](../../evidence/04/0481d3cecc5526f9d09eefdb71e95399f4182745158761d5264047039ca19fb6.png) · [采集 JSON](../../evidence/61/616f11502cb8935cc91c776d4bf8e8d11872ee37e455659daf63bbe0757d4ecb.json) · [日志](../../evidence/e0/e03883323673556a144f18723853c2345b30963a9bd41efe2c0655ac8318b4af.log) |

控件目录另有两项文字显示差异。Qt 5 的状态文字在回放中有重影。Qt 6 的状态文字为白色，在本轮目录的白色背景上不可见，采集 JSON 中仍能读到 Ready 或 Failed。独立 Qt Quick 窗口的状态文字可辨认。

## 逐控件记录

| 版本 | 框架 | 控件 | 判定 | 观察 | 证据 |
|---|---|---|:---:|---|---|
| 5.15.2 | widgets | QLabel | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/c8/c8f95d696e607293da72e47fa7e544f8b2b7555b59bf9771fb47f65697e6635a.png) |
| 5.15.2 | widgets | QLabel-rich | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/6d/6d9205b1d4663977c816d26a0ed316cee02569aaa52cedaff71f03dbce4ec324.png) |
| 5.15.2 | widgets | QPushButton | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/9a/9a8ce226db881111f9fbf87bdb289784e0d336081bf71dd5c436fd865d93bae5.png) |
| 5.15.2 | widgets | QToolButton | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/96/9660caa167ee1f7981a29a845f5c4ef85934bfe9602ae22ccedb118c1e58fa8a.png) |
| 5.15.2 | widgets | QCheckBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/2c/2c987518920d6609da97a041065a8e755960bb9c8da678d762b27b432a398315.png) |
| 5.15.2 | widgets | QCheckBox-partial | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/1f/1f98b7e8ff0277a969e36a369235cfc307ef52a4f5f22a1d43faf43c02cc3f01.png) |
| 5.15.2 | widgets | QRadioButton | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/ee/eee4bca4d3437c043bd81837457bcf2f4309e4900249de2f2441bb1e89bec607.png) |
| 5.15.2 | widgets | QLineEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/2c/2c637c5ec62ee5127e4eb8ba08f2cf3482ba998ea321ddd10e6adceef68a4ed0.png) |
| 5.15.2 | widgets | QLineEdit-password | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/3d/3d89d3dfc33ad4360e95c099bf8907a6b20926b3031cfcc15c3ce4f84001e654.png) |
| 5.15.2 | widgets | QTextEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/42/42c3430977e4c7d2a3dc09560a84d58e03616a4c4b0960d7635e904b3059c768.png) |
| 5.15.2 | widgets | QPlainTextEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/1d/1d9efe95fd13ba607055011761931dc7a72748d6407a7fd0d4492fc6905656f6.png) |
| 5.15.2 | widgets | QTextBrowser | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/5e/5edd237c1b126fcdfa7e5eec0f32f298aab12a9f0c5537a29aef0551000dc3a9.png) |
| 5.15.2 | widgets | QComboBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/00/00a35da1a49cba7d1f9fba78bb2921b3b73cc73267aa0eaa06a5b89a60261dcb.png) |
| 5.15.2 | widgets | QComboBox-editable | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/d2/d278ef2e25da948ebcb57e1b07ce0b66b7642bb315768c8763a8875e9cb0a718.png) |
| 5.15.2 | widgets | QSpinBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/8b/8baf120e4abc25ed1c004f817d54b12e85791ba2b6aedcf1f3b33fe171ec7ee3.png) |
| 5.15.2 | widgets | QDoubleSpinBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/25/25ea9550b7cd0157b9e7cb157517bdcd74773df0f61c4ee0c61c456d5bbd30a7.png) |
| 5.15.2 | widgets | QDateEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/34/343e7e7a9b004c563f1fc5f178f976e36c7f98dc672d972b4d03d5dda89f87cc.png) |
| 5.15.2 | widgets | QTimeEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/70/70a8de707b9e0aca42ad52b0af76f91b98a991816565468a4a7e639ac6a87cae.png) |
| 5.15.2 | widgets | QDateTimeEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/6a/6a2a29a17def02d2763b369ceabb6a73956cff0a73b7da5e2bc858405acc9d09.png) |
| 5.15.2 | widgets | QProgressBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/88/88a609c3f0e43da0c5fa32e54bc5047e5de4632a6423e7a1f60cc6d487472d6b.png) |
| 5.15.2 | widgets | QSlider | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/ff/ff6f0fca243966cf8b5c0055affe9fced38a121cb9eb280452525ed7de12c39f.png) |
| 5.15.2 | widgets | QScrollBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/da/dade1792fa622641ae7f711901bf9bdc277d927fabc53a38e3044af761c73ea6.png) |
| 5.15.2 | widgets | QDial | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/52/523c0d341576dba0158baedd868f3be088514d20c9a350c867495bc3282b2b77.png) |
| 5.15.2 | widgets | QLCDNumber | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/e2/e2d9c6a8e145e7e62da08eb9a00784e8a9b3c821ea8b43c80e2f7abebba810dd.png) |
| 5.15.2 | widgets | QGroupBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/3f/3ff7ca7831abf84df75d0e8916d23edbe736c086c99650e3a7223b35bafdc8ae.png) |
| 5.15.2 | widgets | QTabWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/c7/c79b95e8de6c97ee2161678e9805ed8da6717a244a0c418532b27de13f5b24aa.png) |
| 5.15.2 | widgets | QToolBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/81/81f66ba3c89a64e5254606a32ac7c678a6c4b3dcc9d24fc372b2d73dc2787c30.png) |
| 5.15.2 | widgets | QMenuBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/05/05709d9ebdc5b967277a8ed0ce3c29c15b6be6f9984aad2abff0d80e5d99b5c5.png) |
| 5.15.2 | widgets | QMenu | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/42/42cbbbc2e3fdf1c39639a77181c9fb968b2317de8f2b93e3f82ff04e56b2a49d.png) |
| 5.15.2 | widgets | QListWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/63/6382da45e2d33b5335a8f72cfdfa40ac76b3072f04031ce92aebd38499efea1c.png) |
| 5.15.2 | widgets | QListView | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/08/08320939249bd2e8fa46a54a05f7082d93d02eab6acfcc0451956fcb8a44fbd1.png) |
| 5.15.2 | widgets | QListView-icons | ✅ | 网格条目文字已出现；样例没有实际图标，图标不在本次验收范围。 | [配对图](../../evidence/e1/e1e98b78b5d53688e8226908829feba17a03b23531a911a0f835c9149cdd0c1c.png) |
| 5.15.2 | widgets | QTableWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/f2/f2f4aac3661f5329e23f8ae8c71b33c603f2e38f7d632862fc3098b10f170bfe.png) |
| 5.15.2 | widgets | QTableView | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/cb/cbe8ed7cfb9105250d3f0149652e73ba8b8d7799ec63e4f4bd02d9e7fbbb4569.png) |
| 5.15.2 | widgets | QTreeWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/47/47902ce15851e1847d266355e25b6459c81a00dd43f0a51fe31bb636b67c7210.png) |
| 5.15.2 | widgets | QTreeView | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/49/49ece2fb2ba7ec12e316cc85957449be78dfcd4449ff4cf5917880052600e5ac.png) |
| 5.15.2 | widgets | QCalendarWidget | ✅ | 月份、年份、日期网格与选中日期已出现；图片占位和主题差异为备注。 | [配对图](../../evidence/f4/f4fb3c9fcb9fde5902769d5cf6fdf5885e2498fc1e3e2cb2ccdeb604a845aa03.png) |
| 5.15.2 | widgets | QDialogButtonBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/5f/5f09ab32f704c945154d01bf773eb9439b54a556853ccdea6c9db6258b4dbaff.png) |
| 5.15.2 | widgets | QStatusBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/c1/c153c3f4685f9a10ed06bb4b317c56a97845e18926339656d18db8307c082a21.png) |
| 5.15.2 | widgets | QScrollArea | ✅ | 可见的滚动容器、横纵滚动条已有对应元素；原图正文不可见，不对未显示正文作结论。 | [配对图](../../evidence/7a/7ad318b005fde06f2c3709eb72c8f9e550d53d3f90251be51c640b3844c71da1.png) |
| 5.15.2 | widgets | QSplitter | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/84/84e3869ee9e3675a76d80cdd942098a90b5f53068c5edef2f432962e6137d0a9.png) |
| 5.15.2 | widgets | QStackedWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/f3/f3f61166cdd1c6bd20c9267eddab1d68aaa32d3c5d92b51ddd15a3de3f9dfe6e.png) |
| 5.15.2 | widgets | QFrame | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/c2/c217949a476c2b894aced56b042e9d0705c780e3017547c42b82c0e3abf5d43a.png) |
| 5.15.2 | widgets | QGraphicsView | ✅ | 视口中的 Graphics text 与原图位置相符。含代理控件或受保护图元时按占位处理。 | [配对图](../../evidence/e3/e32ad8faf75437f21ec5627f83cd7a0ab3b0d90615f3bd6a14eec092b5f5d253.png) |
| 5.15.2 | qml | Text | ✅ | 正文已出现。 | [配对图](../../evidence/b1/b1bcd01a9d15f44a201b32c149498bd0acfe6a5f4b5a8b415b7dbc728168f149.png) |
| 5.15.2 | qml | Text-rich | ✅ | 正文已出现；粗体/斜体差异不阻碍本轮通过。 | [配对图](../../evidence/94/941ed86b106a091697c8bc42fdfa29775dddd40c0aad79458987eaac2dcd13e1.png) |
| 5.15.2 | qml | Rectangle | ✅ | 矩形、填充及边框已出现。 | [配对图](../../evidence/71/7133b958e9f6de8f2c26d4272449b38043fd878e3f468f864ab98cd5cb10cb7f.png) |
| 5.15.2 | qml | Button | ✅ | 按钮文字及对应区域已出现。 | [配对图](../../evidence/0e/0e55546c72a8ad7c590812a052a5e0c461f936c72ada560c9b57e0ba6bf42ff8.png) |
| 5.15.2 | qml | RoundButton | ✅ | 加号与圆形按钮区域已出现。 | [配对图](../../evidence/46/465f00c09c92f5be32ee552962678a1ef5d25dd3bfd8dc64bda779ebfbdacd5a.png) |
| 5.15.2 | qml | ToolButton | ✅ | 按钮正文已出现。 | [配对图](../../evidence/56/569fc9a9fe05c7aa3cc336d33f10db6006d6ea046ac94164d1a1f6b495243c07.png) |
| 5.15.2 | qml | CheckBox | ✅ | 正文及勾选标记已出现。 | [配对图](../../evidence/fc/fc794468953fca1dbf550ebcbe187702f3d183644e591c666ff766113e1fa2ec.png) |
| 5.15.2 | qml | RadioButton | ✅ | 正文及单选标记已出现。 | [配对图](../../evidence/d0/d08a1b2a277feaef1f3a4902588b86fe4da20c8add16eb26f272eaf3f5202c26.png) |
| 5.15.2 | qml | Switch | ✅ | 正文、轨道及滑块已出现。 | [配对图](../../evidence/b7/b77e73bb480c34c9d607c52c4d527ae1fb9f9d771282b610e2b1a063db71d8e4.png) |
| 5.15.2 | qml | TextField | ✅ | 编辑正文及对应区域已出现。 | [配对图](../../evidence/08/08397d0960e2f211ca93b171f904f79ce9a636245d5f57054446281b25de5cdd.png) |
| 5.15.2 | qml | TextArea | ✅ | 两行正文已出现。 | [配对图](../../evidence/33/33189c5f101c17224ab0ccd397d9c8a644837123c511fabe09f628925f9a9b63.png) |
| 5.15.2 | qml | Label | ✅ | 正文已出现。 | [配对图](../../evidence/4d/4d3f21384f10acbf98da68af80e5a4df9ac91c1c42a6ce37e47deafc420960e0.png) |
| 5.15.2 | qml | ComboBox | ✅ | 当前项及对应区域已出现；Qt 5 箭头为图片占位，保留为备注。 | [配对图](../../evidence/3a/3a41e19228f35541155e90745742076a1406f838ed2bbb8a1185f14c3325f2b8.png) |
| 5.15.2 | qml | SpinBox | ✅ | 数值及增减按钮区域已出现；具体符号和布局差异为备注。 | [配对图](../../evidence/ed/eda65697759edd58ef0b1c10667f37604181738437a29555f9b2222febbaf286.png) |
| 5.15.2 | qml | Slider | ✅ | 轨道及滑块已出现。 | [配对图](../../evidence/54/549ff03e087d83875494da8142579553aee2c20c974b4f635a0248b5457b8f4e.png) |
| 5.15.2 | qml | RangeSlider | ✅ | 轨道与两个滑块已出现。 | [配对图](../../evidence/f4/f40bab96ca8811d3142d32b4e1e7df98692dec5e1e65344bc70d9ce5cfecc057.png) |
| 5.15.2 | qml | ProgressBar | ✅ | 轨道及进度填充已出现；形态和颜色差异不阻碍通过。 | [配对图](../../evidence/53/53c996cc4b5b6191a92c620fa4716e82a345cac2b66584e8121a395252e4a9d2.png) |
| 5.15.2 | qml | BusyIndicator | ✅ | 运行时十个圆点组成忙碌环，停止后消失。回放使用固定高亮位置。 | [配对图](../../evidence/1a/1a17e8c318f40c49ef4f5f12045eed8255e637eb0a12bc9073e13ee4c13ef5ad.png) |
| 5.15.2 | qml | Dial | ✅ | 圆盘及数值指示点已出现；渐变和指针形态不作为通过条件。 | [配对图](../../evidence/e1/e1407c457a967f65088f296d5619273ff6a14df74f9b086f43a1a36127fe757e.png) |
| 5.15.2 | qml | ScrollBar | ✅ | 滚动滑块已出现。 | [配对图](../../evidence/ab/abdae283cb577fd639d29fc1fcdcf3e2e2f69cc107b7b60e0cd6b28497aa8712.png) |
| 5.15.2 | qml | ScrollIndicator | ✅ | 滚动指示条已出现。 | [配对图](../../evidence/bc/bcdefa47e59d81d4433027d443edcff48a90373701b7b7198984120994a0bc5b.png) |
| 5.15.2 | qml | PageIndicator | ✅ | 多个圆点及当前项区分已出现。 | [配对图](../../evidence/c8/c8e2cfc54f0ee574389b3025f48544a5377e08047fdae523dd6735ce76f0e36e.png) |
| 5.15.2 | qml | GroupBox | ✅ | 标题及内容已出现。 | [配对图](../../evidence/69/6902db60a6e25a94e054b64360885213a0a5cd33fca0ab605d592d191811629e.png) |
| 5.15.2 | qml | Frame | ✅ | 内容与外框已出现。 | [配对图](../../evidence/4a/4a901dc94ee95ac7dad5d19ed7f4545134491e914ca1d65b159fd2447fdbe159.png) |
| 5.15.2 | qml | Pane | ✅ | 内容已出现。 | [配对图](../../evidence/a0/a0349b707e4b2e248137c3c66cc7c8fe578f87a551717939d00aa128352dd4b0.png) |
| 5.15.2 | qml | TabBar | ✅ | 两个页签文字和对应区域已出现。 | [配对图](../../evidence/6b/6bf04847035d37598c1bd80587878423f62d30ccafaca35a5151680a59b4e67f.png) |
| 5.15.2 | qml | ToolBar | ✅ | Open/Save 与分隔元素已出现。 | [配对图](../../evidence/76/761243b55c7ea6d97e24af3ce21597e0e7d188f7e94910947d0d3ee0e68d7075.png) |
| 5.15.2 | qml | DialogButtonBox | ✅ | OK/Cancel 按钮已出现。 | [配对图](../../evidence/fa/face9158753f6b2c69cde5a3e4e7e1cc5cef553b35fc7d80163faf73f8e5a9ba.png) |
| 5.15.2 | qml | ItemDelegate | ✅ | 条目正文已出现。 | [配对图](../../evidence/ce/cebdc8901e63a4156ec1c14df11ea66e873e4138d171bebf08a561c54d24231a.png) |
| 5.15.2 | qml | CheckDelegate | ✅ | 条目正文与勾选标记已出现。 | [配对图](../../evidence/e7/e75317cf56ee0bd290e69a0df9903ae140440debb89f0aaf8b400106f43bde74.png) |
| 5.15.2 | qml | RadioDelegate | ✅ | 条目正文与单选标记已出现。 | [配对图](../../evidence/58/58d19a026d6c029d85dec31933823004f7feb2961de3848e4f97b4eed6849216.png) |
| 5.15.2 | qml | SwitchDelegate | ✅ | 条目正文与开关已出现。 | [配对图](../../evidence/f7/f72e2968a4e2bbed63787697bdac5152cebd50d2b8bf149b14ba20073ecb6773.png) |
| 5.15.2 | qml | SwipeDelegate | ✅ | 条目正文已出现；本轮不验证滑动交互。 | [配对图](../../evidence/00/00f5204d990be55062cf8d72b7d378365f51d087257236d6cbb58a02960f637e.png) |
| 5.15.2 | qml | DelayButton | ✅ | 按钮正文及对应区域已出现；不验证按住动画或进度环。 | [配对图](../../evidence/1a/1a763bf395edda9d9f77a8207e7009466a233264a05a10add23531462e10562e.png) |
| 5.15.2 | qml | Tumbler | ✅ | One/Two/Three 已出现；淡色文字原图也较淡，不据此判缺失。 | [配对图](../../evidence/cd/cd8f54fc3bbea244dc0f4f8070d8ad3ca60040ec8511f081f2fc12070741ea88.png) |
| 5.15.2 | qml | ListView | ✅ | 三个条目正文已出现。 | [配对图](../../evidence/a4/a42c1b0913f4d25bde6fce0f595f5d9854648c0bfd4f347a40a988223aada339.png) |
| 5.15.2 | qml | GridView | ✅ | 三个网格条目正文已出现。 | [配对图](../../evidence/19/192d4487c250ab415d9a8b310fa6af5f2ad196a6e3302cc9715ba86c8056a164.png) |
| 5.15.2 | qml | StackView | ✅ | 当前页面正文已出现。 | [配对图](../../evidence/a6/a68b910192449241b4b284d69807fc854a103a394e24067d9538d24405c1dc9e.png) |
| 5.15.2 | qml | SwipeView | ✅ | 原图中的两页正文均有对应；本轮不验证翻页。 | [配对图](../../evidence/a8/a8f870a0c03e7f39764ef632e9b69a10491aaf03155754c5b8f158a8aa595cc3.png) |
| 5.15.2 | qml | ScrollView | ✅ | 可见正文已出现；本轮不验证滚动过程。 | [配对图](../../evidence/2b/2bb637358aaa7194175079ce45e7aa486596b510e3f0c4e49fae05fc421147f9.png) |
| 5.15.2 | qml | Menu | ✅ | 菜单项正文和分隔线已出现；内嵌弹出样例。 | [配对图](../../evidence/1c/1c35fda96a49558c7f9b8806e3f7854b2e19f8cd618ee0675006f1dd2587d8b4.png) |
| 5.15.2 | qml | Popup | ✅ | 弹出内容及对应区域已出现；内嵌样例。 | [配对图](../../evidence/0a/0a46bbe8fff2639121e6f6ebf4561cb9cfee094e9ccdf401c64773e7b9d5f887.png) |
| 5.15.2 | qml | Dialog | ✅ | 标题、正文、OK/Cancel 均已出现；内嵌样例。 | [配对图](../../evidence/be/be48aad2fb45786506d7dbcd852ad74711ba016a57153022b15f49060857e542.png) |
| 5.15.2 | qml | ToolTip | ✅ | 提示正文及对应区域已出现。 | [配对图](../../evidence/c6/c6ff89ee6453aea52b673a1e390317a7e3508394c6edde272885c21e0eba2b3f.png) |
| 5.15.2 | qml | Canvas | ✅ | 允许文字与图片时，蓝色矩形出现在对应位置；图片遮罩时回放只显示 Canvas 占位。 | [配对图](../../evidence/9d/9db6f2b047fc91a0948de3afcf5c6f4dda7049526c8dd12c099885537f85f2b5.png) |
| 6.8.3 | widgets | QLabel | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/4a/4ab5169a916071819963c0d9505760011e6a4dc0c4e385df46d4b1bb5c933113.png) |
| 6.8.3 | widgets | QLabel-rich | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/32/32f4c9bcda7857e31d837e22dda5276d96973c7ae463ae1ee64d85db6452a7dd.png) |
| 6.8.3 | widgets | QPushButton | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/23/239eeaf7ad3cba6ee04e77dc3d2e4d94c7f066e7ae12ed5a9679f1764c6e5eec.png) |
| 6.8.3 | widgets | QToolButton | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/a0/a0b018ff2b0359ed37e5bf2216139e28b58c2f943d2cbcecf38560e254290830.png) |
| 6.8.3 | widgets | QCheckBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/75/75750d09118dd5ca49b6a9fc748af738bb6638f0d4d76ef280f852ea3ee7382b.png) |
| 6.8.3 | widgets | QCheckBox-partial | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/91/91c56ba410f8a9f610d428b0dfc8a3cc4c819e35a61ccccbada18874487b8242.png) |
| 6.8.3 | widgets | QRadioButton | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/2d/2d4763d3978302d5f985c7285484bf32044511a79133ad6e11a2a2f71e9a8ce0.png) |
| 6.8.3 | widgets | QLineEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/57/573ddb1f7870583442f187d07a531d4ef6262fc89ef06eb28029818b14510f3f.png) |
| 6.8.3 | widgets | QLineEdit-password | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/52/52c739c1cdac47d1c4f596539f14b6e994ad09bc57e4afeeeb388cd2a7f0c75e.png) |
| 6.8.3 | widgets | QTextEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/ea/eae388a39fa13cf7e04b419104cfcf8c40befd6e3bfdf888f5b9b353c62c19f0.png) |
| 6.8.3 | widgets | QPlainTextEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/74/74adf99a1f96710fa658a24f64001ebeaf3dcf95ff8b9c4ee34d9a89aa124eb7.png) |
| 6.8.3 | widgets | QTextBrowser | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/83/83ec68316b63e33cc4cc18d31e62cb10324d6cbbba41bbc559b8c8526005747b.png) |
| 6.8.3 | widgets | QComboBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/d4/d4869ee47d9b3fc4a6939ab4d13b63acc3f8c88c78eb36a13ea43b8cfd81e533.png) |
| 6.8.3 | widgets | QComboBox-editable | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/9e/9ec70b97bc1f3bf2fbbc3d9a0c60492a098342ac1461355c142aaa342e9c8bae.png) |
| 6.8.3 | widgets | QSpinBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/5c/5caa707dd96ee25d6fcfdd4e567b3d616349c797c6066e25b5d47170960b9304.png) |
| 6.8.3 | widgets | QDoubleSpinBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/18/189bad7770cec06d0d8ff4c4e5e9d7cf134ef471c64e940075ffc2af699ecd15.png) |
| 6.8.3 | widgets | QDateEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/58/58ccd6295d38b0a8f532c59a9de3e05f46d73a509251fa47b2cb15570c9f4ab1.png) |
| 6.8.3 | widgets | QTimeEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/87/8732a9080cd95b4eeac26849c258509a39146203eb63d75ed096d1ae107f07f2.png) |
| 6.8.3 | widgets | QDateTimeEdit | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/9f/9f8112ac9e76f5261fe0bf91f61adf407f5978068bd489ded12369e749977885.png) |
| 6.8.3 | widgets | QProgressBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/c5/c56a242d8231f02f9b2e2a0a4f72b4ff985099a10a63ccb67d5cf78d552f2074.png) |
| 6.8.3 | widgets | QSlider | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/b8/b8117e6eccfc5e984ce251e04a315468201c0c90c56b56c9a105785d32b4e44f.png) |
| 6.8.3 | widgets | QScrollBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/f1/f1283d88343b674da684654b4e0a6966c48d3cd859788780dc091632bd25cb0b.png) |
| 6.8.3 | widgets | QDial | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/ad/ad98486879c0ec3f15c3353c3b8bb89e88edfb68356758de5f72097ed88551ff.png) |
| 6.8.3 | widgets | QLCDNumber | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/2d/2d892979b83d4ea495f818e31befd8710d72185970dc4b45d8771fd9eaf09e55.png) |
| 6.8.3 | widgets | QGroupBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/bb/bb43b356906ee8eff977bf907dfc004276774ed4b54f912a324601d957c5fff1.png) |
| 6.8.3 | widgets | QTabWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/14/147066549bec24e5078395d1201b27871d419858aae94703bad1748f2add1ce2.png) |
| 6.8.3 | widgets | QToolBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/d5/d53f18809c6e16f2968aa6974fc022c0da3b2a8f32f179dd6aa823db44f5654c.png) |
| 6.8.3 | widgets | QMenuBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/ab/abe18532e937b31ecba7673cdc8a8b8e6f3733d7fe0f0e9f27fe5941fca1a578.png) |
| 6.8.3 | widgets | QMenu | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/f6/f60a5308ba890e4f29c7ee52ca1005b7bd31140effab307a7ca2b37f35db68a0.png) |
| 6.8.3 | widgets | QListWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/e8/e862d92aec3acf5cceebdf2da749249cf10d7317dc7529d4fa6e365219258ec9.png) |
| 6.8.3 | widgets | QListView | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/03/033be3e5dafd7a95817165c234f3e8dfa27d3bc4b26c11a1aa4e983b6bec425b.png) |
| 6.8.3 | widgets | QListView-icons | ✅ | 网格条目文字已出现；样例没有实际图标，图标不在本次验收范围。 | [配对图](../../evidence/14/14b277232a2ae8b3997d5c26188ceb67b39fa44176bdf107dec4d586266fcc54.png) |
| 6.8.3 | widgets | QTableWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/23/2309ae5e26acb79776159ede5819fa2f4565bc65839a2da1e65553ccb4980a0f.png) |
| 6.8.3 | widgets | QTableView | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/17/1748cacb3827a5c0aec34b11f222e76f6c4b04615bbcbab17df6217508d63359.png) |
| 6.8.3 | widgets | QTreeWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/cc/cce981a6b99f5d1acbb6c589196b9d3732913f4ba33da20e5e5a20d9120534ff.png) |
| 6.8.3 | widgets | QTreeView | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/7f/7fc258c1fa0d85181830c26ce3ee3a2b2976a5270856d7aa24ce1034bb576d7a.png) |
| 6.8.3 | widgets | QCalendarWidget | ✅ | 月份、年份、日期网格与选中日期已出现；图片占位和主题差异为备注。 | [配对图](../../evidence/38/38e7cf67c33e218f2f3b74ad9e3e31f000c50874e11f4334771acc92f7889575.png) |
| 6.8.3 | widgets | QDialogButtonBox | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/2a/2aa5059d7b3012cee1b68830988aeb88812349d22c359710c99dc0c487d75c44.png) |
| 6.8.3 | widgets | QStatusBar | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/84/84d6bfb886f5c874024ddcaa16716ec17e5796fb631a7b2a4696f4cdc4e47deb.png) |
| 6.8.3 | widgets | QScrollArea | ✅ | 可见的滚动容器、横纵滚动条已有对应元素；原图正文不可见，不对未显示正文作结论。 | [配对图](../../evidence/08/08f87dd3227fbcf0ce3d9e86c7bb66a733e6c3bcb1bc2c4f181a509e2180ecc0.png) |
| 6.8.3 | widgets | QSplitter | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/17/17f295ed224fac3e2c730cb63d7fafcf640c7806be1f97096e97e9cd8737572d.png) |
| 6.8.3 | widgets | QStackedWidget | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/37/378dd8f8293cfa31ffb9c2b7750c14cd41023311bb1f420cc92b47a6b227d3c9.png) |
| 6.8.3 | widgets | QFrame | ✅ | 主要内容已有对应元素；字号、主题、边框和焦点装饰差异不作为本轮失败条件。 | [配对图](../../evidence/d0/d0510949208134cb2e4bbdbdb305fd9e700cc361066aa08d2453ce89c2ea5d12.png) |
| 6.8.3 | widgets | QGraphicsView | ✅ | 视口中的 Graphics text 与原图位置相符。含代理控件或受保护图元时按占位处理。 | [配对图](../../evidence/39/392fa8b198f2bf4ff74fed43b838aeba860ce53034c4b5ad9c36a98e8ec89929.png) |
| 6.8.3 | qml | Text | ✅ | 正文已出现。 | [配对图](../../evidence/8a/8ab57b54da71498ca790d000097f017e45e7f0d01ef4baa0cfc5aa2ba25e7dcf.png) |
| 6.8.3 | qml | Text-rich | ✅ | 正文已出现；粗体/斜体差异不阻碍本轮通过。 | [配对图](../../evidence/3a/3af6c6b3bdb029900029a3a364de1c6a3f72df38ddfc1e17452cb9eed2a6a225.png) |
| 6.8.3 | qml | Rectangle | ✅ | 矩形、填充及边框已出现。 | [配对图](../../evidence/71/7133b958e9f6de8f2c26d4272449b38043fd878e3f468f864ab98cd5cb10cb7f.png) |
| 6.8.3 | qml | Button | ✅ | 按钮文字及对应区域已出现。 | [配对图](../../evidence/29/291c3f404bf6dd3835791f0df0d3d9535eb18bf1561fb8a06df84377b36b9643.png) |
| 6.8.3 | qml | RoundButton | ✅ | 加号与圆形按钮区域已出现。 | [配对图](../../evidence/72/72aa0c640cddf77f9ecc8452d2c95858a2ef0b17ab55463111bb52688dca331b.png) |
| 6.8.3 | qml | ToolButton | ✅ | 按钮正文已出现。 | [配对图](../../evidence/a2/a2aa28a9f91269fbf2a5e6069d268d4f012d5ac5d8950c1bdb002d6f357bc829.png) |
| 6.8.3 | qml | CheckBox | ✅ | 正文及勾选标记已出现。 | [配对图](../../evidence/57/57d318b6182e2d2d9a708e980bea8817bc90897646dcf5e9ef8fea6af71dde30.png) |
| 6.8.3 | qml | RadioButton | ✅ | 正文及单选标记已出现。 | [配对图](../../evidence/05/05db1970415ab201b62ebb09f2e4157de4c602d7cae344a15cc3101b4b3c4940.png) |
| 6.8.3 | qml | Switch | ✅ | 正文、轨道及滑块已出现。 | [配对图](../../evidence/30/30976e511df42d2a9347681e8dcb37e9bfeb91d7da55217524ad790896049d21.png) |
| 6.8.3 | qml | TextField | ✅ | 编辑正文及对应区域已出现。 | [配对图](../../evidence/5a/5a056552f197de9256e11f73142a37bc9a3efbeea3f13cccc536f8524ffaecb6.png) |
| 6.8.3 | qml | TextArea | ✅ | 两行正文已出现。 | [配对图](../../evidence/7b/7b98eb864c9fa5fc61bb5d912d5a0d14ea1b657cab7876a0dbfbcb0aaaeb00cf.png) |
| 6.8.3 | qml | Label | ✅ | 正文已出现。 | [配对图](../../evidence/9f/9fac4ddf32d836b4d6900298dc3fa85cb97bdbc6ddfc32d76984bfdb72eb916f.png) |
| 6.8.3 | qml | ComboBox | ✅ | 当前项及对应区域已出现；Qt 5 箭头为图片占位，保留为备注。 | [配对图](../../evidence/b2/b281c509abd4fd2dad108710fb814739d976a492291fbc7967faff4df8460e49.png) |
| 6.8.3 | qml | SpinBox | ✅ | 数值及增减按钮区域已出现；具体符号和布局差异为备注。 | [配对图](../../evidence/3d/3dbbed74f31eb62671411f4f0cacdccc582de96c276b812ae3832f97f07ff1b7.png) |
| 6.8.3 | qml | Slider | ✅ | 轨道及滑块已出现。 | [配对图](../../evidence/0d/0db533d4a725d287c6cb371a01480f59d7dbb3329b4a3d46005e9485d744b035.png) |
| 6.8.3 | qml | RangeSlider | ✅ | 轨道与两个滑块已出现。 | [配对图](../../evidence/00/00f59d283607d4b9082db23231593b7d44c30c67ab0d52c58f1787ebabe0dd13.png) |
| 6.8.3 | qml | ProgressBar | ✅ | 轨道及进度填充已出现；形态和颜色差异不阻碍通过。 | [配对图](../../evidence/61/614da02462fee4ae64d1974d1cc1f300a5f8846bc92553ce39791b1bf55350d1.png) |
| 6.8.3 | qml | BusyIndicator | ✅ | 对应位置已生成黑色方块，按用户“有对应元素即通过”标准通过；圆环形态与旋转动画未还原，仅记备注。 | [配对图](../../evidence/bb/bb49b37cd7d842330576e390963ee6b6d69b653bd93158fbae7ffb9e5fd891b9.png) |
| 6.8.3 | qml | Dial | ✅ | 圆盘及数值指示点已出现；渐变和指针形态不作为通过条件。 | [配对图](../../evidence/24/249915b62a7b2f7154b625ecdd49ccd65e84cde8b4c4d439f1ff6997af6b5f60.png) |
| 6.8.3 | qml | ScrollBar | ✅ | 滚动滑块已出现。 | [配对图](../../evidence/69/69bd58e9b4d1ed00591c54757199d82d4a481cfb70b24c4a6db8a0ac45613e22.png) |
| 6.8.3 | qml | ScrollIndicator | ✅ | 滚动指示条已出现。 | [配对图](../../evidence/71/7107d4585f0f59f2c171ed012ae995d3827815573b3ceb62e756510e2ea0d81a.png) |
| 6.8.3 | qml | PageIndicator | ✅ | 多个圆点及当前项区分已出现。 | [配对图](../../evidence/e0/e0aebffd67e6585d4f2da38a8443baff79f5881b3de02f3e76883617c9343e04.png) |
| 6.8.3 | qml | GroupBox | ✅ | 标题及内容已出现。 | [配对图](../../evidence/e1/e1e5df5c542bc9dcdc9c613265c4bdc31935b5ef20a7a75324d417fdb55ad8f2.png) |
| 6.8.3 | qml | Frame | ✅ | 内容与外框已出现。 | [配对图](../../evidence/a9/a98554a10d0d6c675d0d6369c8dc325fdeefea4f0e11cc65a5d68533c3965053.png) |
| 6.8.3 | qml | Pane | ✅ | 内容已出现。 | [配对图](../../evidence/7a/7a08344a69b932619b90ee59dcb3850eabc36f4824bdf0f02a4209bb3af8d9e8.png) |
| 6.8.3 | qml | TabBar | ✅ | 两个页签文字和对应区域已出现。 | [配对图](../../evidence/c5/c5328f58f7cf25a4fb46eff1780de447c99a9a2d7f118042511b06d8e4690412.png) |
| 6.8.3 | qml | ToolBar | ✅ | Open/Save 与分隔元素已出现。 | [配对图](../../evidence/25/25c82b700c228ba7d2315e45a3c26f73d765d2bd2fb91ab0dae60a33c45127af.png) |
| 6.8.3 | qml | DialogButtonBox | ✅ | OK/Cancel 按钮已出现。 | [配对图](../../evidence/5a/5a8349e17c03f6719d0483419336b68b1bc43ea52caa43d690792508f9dd535f.png) |
| 6.8.3 | qml | ItemDelegate | ✅ | 条目正文已出现。 | [配对图](../../evidence/02/02723f4fc00fc16e3e085199f403286f68db69d45d13ed5ea0a699f40dee7f9f.png) |
| 6.8.3 | qml | CheckDelegate | ✅ | 条目正文与勾选标记已出现。 | [配对图](../../evidence/e6/e6536d1e816000ec1f4a2027db8fdc026c0c98d6db5bba8dd365a96d63e7fe32.png) |
| 6.8.3 | qml | RadioDelegate | ✅ | 条目正文与单选标记已出现。 | [配对图](../../evidence/af/af43c1563a2ca36c89fc42426564eb4c499b78d3152fbf9bbe71e648e148e55d.png) |
| 6.8.3 | qml | SwitchDelegate | ✅ | 条目正文与开关已出现。 | [配对图](../../evidence/2a/2ac6708376c27f5dabae1af020dc1ade312e9e48611ce473777e7bbfd51908b1.png) |
| 6.8.3 | qml | SwipeDelegate | ✅ | 条目正文已出现；本轮不验证滑动交互。 | [配对图](../../evidence/72/72f203f250e42ae401c29343db407ec811cdf5a95dc4ec587dd5283e8131e44e.png) |
| 6.8.3 | qml | DelayButton | ✅ | 按钮正文及对应区域已出现；不验证按住动画或进度环。 | [配对图](../../evidence/66/6607847b02e6a56cfb4e14a11ba14bc443e10f02955666ec998240f2986449c2.png) |
| 6.8.3 | qml | Tumbler | ✅ | One/Two/Three 已出现；淡色文字原图也较淡，不据此判缺失。 | [配对图](../../evidence/6d/6d44e4ff8d9fddb37d8e3cf9dc539bb6d63a50f3793672eeafeb065a4436d427.png) |
| 6.8.3 | qml | ListView | ✅ | 三个条目正文已出现。 | [配对图](../../evidence/48/48286367de2e85b59b81c31f68201c818dd61362423ab51a72b2d70a950947d3.png) |
| 6.8.3 | qml | GridView | ✅ | 三个网格条目正文已出现。 | [配对图](../../evidence/e8/e890c4709e2ee461a609ca691f85fa7363d15136ff7bf04e8794f2360e2d9a59.png) |
| 6.8.3 | qml | StackView | ✅ | 当前页面正文已出现。 | [配对图](../../evidence/53/539205e91e30cf4c409421a8e716c577ed905cda138b0dde637aa249dfe93e69.png) |
| 6.8.3 | qml | SwipeView | ✅ | 原图中的两页正文均有对应；本轮不验证翻页。 | [配对图](../../evidence/d7/d72d2e8159c89ed554105aa3c1b2e806da653f78f1bd536641a83c3f237ff03d.png) |
| 6.8.3 | qml | ScrollView | ✅ | 可见正文已出现；本轮不验证滚动过程。 | [配对图](../../evidence/90/90a443f002989ecc62ffb7cc134ed25b706b8071b3c4d51b7dcb55b95d0c20bc.png) |
| 6.8.3 | qml | Menu | ✅ | 菜单项正文和分隔线已出现；内嵌弹出样例。 | [配对图](../../evidence/02/02cd9de350c8179b9e445bad8ebb4c09f1a954641ccc1c95f5e5a44551515ee2.png) |
| 6.8.3 | qml | Popup | ✅ | 弹出内容及对应区域已出现；内嵌样例。 | [配对图](../../evidence/30/30ce4b7a1f6a92f5801f1f113326d78916e54470f4d372cb63b806d60af248f4.png) |
| 6.8.3 | qml | Dialog | ✅ | 标题、正文、OK/Cancel 均已出现；内嵌样例。 | [配对图](../../evidence/a5/a5a8a7b35df26de7b8cbbd9b74fefec74f4c0f81d6d9aa2e9e63863649a6c695.png) |
| 6.8.3 | qml | ToolTip | ✅ | 提示正文及对应区域已出现。 | [配对图](../../evidence/f3/f3eb29455b8b0d40fe6d5130d0938af824ca2679e7fa5f45d46a4815e90043ed.png) |
| 6.8.3 | qml | Canvas | ✅ | 允许文字与图片时，蓝色矩形出现在对应位置；图片遮罩时回放只显示 Canvas 占位。 | [配对图](../../evidence/9d/9db6f2b047fc91a0948de3afcf5c6f4dda7049526c8dd12c099885537f85f2b5.png) |
| 5.15.2 | widgets | QCommandLinkButton | ✅ | 最终复采的 Next action 与箭头已生成；描述正文和排版存在差异，保留备注。 | [配对图](../../evidence/06/0606c162635853fe0b7313b4032734755e7bfb9ed7439d96c77a2b9adc689b6e.png) |
| 5.15.2 | widgets | QFontComboBox | ✅ | 字体名称 Arial 已生成。 | [配对图](../../evidence/bb/bbb16a76f2267345dcbea4aa96b339ee46dc9b16f63ffe65e371450a0616082b.png) |
| 5.15.2 | widgets | QKeySequenceEdit | ✅ | 快捷键正文 Ctrl+Shift+K 已生成。 | [配对图](../../evidence/bc/bc3b39eed0942947a3a25ecd55ba9cab3de38f8f159daadd6b9ed71b3c9be51f.png) |
| 5.15.2 | widgets | QColumnView | ✅ | 父列条目与 Child column 正文已生成。 | [配对图](../../evidence/81/815026681b1ebba0fb9ea9daea00cc46a0898e2e9d26ce8dfc01af3e70e55e4e.png) |
| 5.15.2 | widgets | QUndoView | ✅ | 两条撤销记录正文已生成。 | [配对图](../../evidence/0b/0b23e93aab854a4c4ef79a08edcaf709f08813b8a18350ede20f3c66385db1ec.png) |
| 5.15.2 | widgets | QDialog | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../../evidence/be/be78738fac129619faced21d31dcf1257d23a5120b763b90c4442cc98ba052a7.png) |
| 5.15.2 | widgets | QColorDialog | ✅ | 颜色格、色相渐变、亮度条和当前颜色样块均可见，旁边的输入框单独映射。 | [配对图](../../evidence/67/6769f4874235332d9a102a1a20120a656fd6467159ed54a5128fd0518192a1a9.png) |
| 5.15.2 | widgets | QFontDialog | ✅ | 字体、样式、字号列表及预览文字已生成。 | [配对图](../../evidence/dc/dc15949d265659b8eb67b72c607311de0fc51203020313bb493e1384edb0d111.png) |
| 5.15.2 | widgets | QFileDialog | ✅ | 合成目录、sample.txt 条目、文件名和操作按钮已生成；不是用户目录内容。 | [配对图](../../evidence/bc/bccf7a0744f6c426ccc0619703fdab5ef21a246ddfd8e99b55ff8eae2143fe14.png) |
| 5.15.2 | widgets | QInputDialog | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../../evidence/92/92279979ee77a559e42d12ff0a608ffce739b9bf8b0b59c96e22dd86acf518a6.png) |
| 5.15.2 | widgets | QMessageBox | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../../evidence/46/466bb4dbf4d8e0f64a3ea1d7460405e9d45f2f8c3681b69a7ce640616beaae19.png) |
| 5.15.2 | widgets | QErrorMessage | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../../evidence/4a/4a667af5efd0ce6b9c1fe5f1b0ad200207ccdfe593c3a680f0dc6560233aa9e8.png) |
| 5.15.2 | widgets | QProgressDialog | ✅ | 任务文字、45% 进度和取消按钮已生成。 | [配对图](../../evidence/3a/3acdb2adbafeab95b1935b4a0a0403176c59605a810e04a0a1291950a6f5c6cf.png) |
| 5.15.2 | widgets | QWizardPage | ✅ | 当前向导页的标题/选项或正文已生成；仅判断截图可见部分。 | [配对图](../../evidence/7e/7ed5626d6d52213ac3ba9b2c17da9d5d13911c4a72a12812b23a7426a11053ae.png) |
| 5.15.2 | widgets | QWizard | ✅ | 当前向导页的标题/选项或正文已生成；仅判断截图可见部分。 | [配对图](../../evidence/62/623733b030ba4c882e1abd61eab261f0a782a7a5e38e01c343f65602e9474b8e.png) |
| 5.15.2 | widgets | QMainWindow | ✅ | 菜单、中央内容及状态正文已生成。 | [配对图](../../evidence/e2/e25f32cd38e9c86f6ccdcbcc3d09aadaab8aceb87fee764666f3b78f3b911732.png) |
| 5.15.2 | widgets | QDockWidget | ✅ | 停靠内容及按钮有对应元素；Dock title 未呈现，记为本例的内容差异。通过范围是内容容器，不代表标题完整。 | [配对图](../../evidence/71/7149f3f700fe702ba1492ea15bc72331e4b7bafd99e906601bfb2b7be2d112f7.png) |
| 5.15.2 | widgets | QMdiArea | ✅ | 子窗口正文已有对应元素；标题栏、窗口按钮未还原，记为备注。通过范围是可见内容容器。 | [配对图](../../evidence/b5/b57994a75db249222421afcb147165d2d0c9158e8d145f3288a6667c869da595.png) |
| 5.15.2 | widgets | QMdiSubWindow | ✅ | 子窗口正文已有对应元素；标题栏、窗口按钮未还原，记为备注。通过范围是可见内容容器。 | [配对图](../../evidence/3c/3cc501c99052ba26a13ac48e81606d8442045377636296fcaf17f6f200075133.png) |
| 5.15.2 | widgets | QToolBar | ✅ | Open / Save 操作正文已生成。 | [配对图](../../evidence/21/219c1263070fb26ea9bd1623a6dcd286b4e1f9391ad6634c6fa7f5651e3a4d7d.png) |
| 5.15.2 | widgets | QSplitterHandle | ✅ | 蓝色分隔手柄有对应可见元素；样例显式设置 Window 调色板蓝色以便观察。 | [配对图](../../evidence/84/84a8c4cf6f489481e6d517030375199619bc1e9a73ed38571db7adffd417fd8a.png) |
| 5.15.2 | widgets | QSizeGrip | ✅ | 抓手点阵在与原图相同的位置可见。 | [配对图](../../evidence/65/6522cede4f7f25ab09c5158c23405a5becce4f82bc6f2f86a3c37d7eb44cadaf.png) |
| 5.15.2 | widgets | QRubberBand | ✅ | 矩形选区的边缘与填色可见。 | [配对图](../../evidence/07/07b34f957764f6b5745b3f9aae1941e150d0198c596dcbb5fd1454acff7891cb.png) |
| 5.15.2 | widgets | QFocusFrame | ✅ | 焦点目标四周的独立外框可见。 | [配对图](../../evidence/af/af24b0438826c838406dd8db1a9524387e108a4d1bcd226cac50eb7ffc66a0c6.png) |
| 5.15.2 | widgets | QSplashScreen | ✅ | 蓝色启动图及白色 Loading fixture 提示可见。 | [配对图](../../evidence/a6/a63a0a208acf704c9b8802c50187dc273dd62ad814d9d23d68c01220bb05677d.png) |
| 5.15.2 | widgets | QPrintDialog | — | Windows 负责绘制此原生对话框，Qt 对象自身无可验收界面，排除于 Qt 控件覆盖率。 原生窗口回放专项结论为 ❌。Windows 原生打印窗口可见打印机、方向、页数与操作按钮，回放只有空背景，缺少这些元素。 | [配对图](../../evidence/d5/d55295a8ed99d90097e53465b45af555956ff2c20a883d16598eef5eb13dae03.png) |
| 5.15.2 | widgets | QPageSetupDialog | — | Windows 负责绘制此原生对话框，Qt 对象自身无可验收界面，排除于 Qt 控件覆盖率。 | 无配对图 |
| 5.15.2 | widgets | QPrintPreviewWidget | ✅ | 原图与回放的白色预览页和蓝色矩形出现在相同位置。文字或图片遮罩启用时，预览区域显示占位。 | [配对图](../../evidence/41/417d6a8bbb3fddb545fa45dd9a8f14d99ca03d957a5fc3f3732958ef809b28ed.png) |
| 5.15.2 | widgets | QPrintPreviewDialog | ✅ | 原图与回放的白色预览页和蓝色矩形出现在相同位置。文字或图片遮罩启用时，预览区域显示占位。 | [配对图](../../evidence/fe/fe7fa5d7f821f2a5db751a24d562f8f887c2b783c665eccb77ddb850becd404f.png) |
| 5.15.2 | widgets | QSvgWidget | ✅ | 矢量图绘制出的蓝底、黄色圆形可见。 | [配对图](../../evidence/a3/a3125044788bfcaf4c0772eacf0a7e84a2f369238d47ead84078405d76e77a28.png) |
| 5.15.2 | widgets | QQuickWidget | ✅ | 嵌入的 Quick 场景按元素回放，浅蓝色背景和中央 Quick widget content 均可见。 | [配对图](../../evidence/29/2979c6b78ff28b15750d97c725fcea87e2fbfd26a35a6905dd178d66c06ddf7a.png) |
| 5.15.2 | widgets | QWebEngineView | ✅ | 真实页面 SDK Webview Demo 的导航、双栏与按钮在同一宿主区域可见。文字与图片按采集策略遮罩。单独使用 QWidget 静态采集时网页内容缺失。 | [配对图](../../evidence/2f/2fa58e3009d1f6aa4efb1711b1043213913a72366c8aab00979454cedd36ce40.png) |
| 5.15.2 | widgets | QOpenGLWidget | ✅ | 蓝色绘制面及中央 OpenGL content 在同一位置可见。 | [配对图](../../evidence/d9/d9e05ffe02d7498c5894d7a4aca3a6f5eabc80abda2ea40d8d4a24a3694316f0.png) |
| 5.15.2 | widgets | QVideoWidget | 暂不支持 | 原图已播放蓝/橙合成视频，回放未呈现视频内容；播放器状态 Playing、videoAvailable=true。 | [配对图](../../evidence/da/dad4b9154abf5eecdfcad0d39bd79dd2360153475395285c1b8206c90961f354.png) |
| 5.15.2 | qml | Item | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/80/80dad08be791f4342a328a5974b9c774a08dfc9f191c6a8ec35bfb13e1d0cea3.png) |
| 5.15.2 | qml | Row | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/22/22505aa238a901d64757aef29349d481796882b97c805a6b003f6e1d2b41f276.png) |
| 5.15.2 | qml | Column | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/8f/8f81b42506e80e8fce43c1db07a002bb5dc95457ba2468ed27ab48313ada55bd.png) |
| 5.15.2 | qml | Grid | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/02/02382dd31233727f0b909d8f0b8b179237e02d1ff9241c1d840c087fc578b205.png) |
| 5.15.2 | qml | Flow | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/ef/ef5a914494d51668917c6c72542b89dea6f73d1fd9aad835988c45109648777e.png) |
| 5.15.2 | qml | Flickable | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/42/422929f50addcfe5b1a5526293003ae7493cc427367f2c4c3fbddeea4c71ff2f.png) |
| 5.15.2 | qml | Flipable | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/5c/5cc6b695dba181ea56112625e1b5baa4a65106b859c7f8e079fc70fc27e0d840.png) |
| 5.15.2 | qml | Page | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/9d/9d0cc3d1c6674b36d8e6a5c277cc402063967dd6e7643635ac69bc1f88a7e48d.png) |
| 5.15.2 | qml | Drawer | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/cd/cdf60c481b7b35eb06b73a4c8d5d8acdeb4712cfefaab5318be52a49d8706bac.png) |
| 5.15.2 | qml | SplitView | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/9e/9e897a5ec9a045241f91a262d40fee35cbaa5cd0da9c2b1ccd0d95252d834216.png) |
| 5.15.2 | qml | MenuBar | ✅ | File / Edit 或 File menu 菜单文字已有对应元素。 | [配对图](../../evidence/8f/8ffd0205ffbf1ae89a50d7abe7cfe4793d5d3161982a83d75ef7a99a81270220.png) |
| 5.15.2 | qml | MenuBarItem | ✅ | File / Edit 或 File menu 菜单文字已有对应元素。 | [配对图](../../evidence/06/06b14c55ff285186b44d30b1c38ca711e6039ab012f1b5a237a52a0e528e097b.png) |
| 5.15.2 | qml | TextEdit | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/d9/d90cdb9ad2b851ddbd32f2a0f45a996ad3cfd90e11e3ce94778b6f3c25fc3611.png) |
| 5.15.2 | qml | TextInput | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/56/56c5a8ad8727755cb7fd47dbe1604f329bec1d0350fef03bf9a5311047051316.png) |
| 5.15.2 | qml | PathView | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/6f/6f0fcb94c9d215e3376a55009d5eced0489d9e3ba5fbec203954b56fcaab5cb7.png) |
| 5.15.2 | qml | TableView | ✅ | 表格正文和对应单元格区域已生成。 | [配对图](../../evidence/9e/9e985f6609b0282c8de83aadf1f2540c8ea103ee096b0a379d8da02936a1ade9.png) |
| 5.15.2 | qml | HorizontalHeaderView | ✅ | 横向一行仅显示 record-0 至 record-3。原图与回放均呈现浅色单元格及边框。回放字号仍略小。 | [配对图](../../evidence/42/421925bc8fcc57f747fce05ec822199695f2ce77f4d6ed07a58afd13c89e64ee.png) |
| 5.15.2 | qml | VerticalHeaderView | ✅ | 纵向一列仅显示 record-0 至 record-3。原图与回放均呈现浅色单元格及边框。回放字号仍略小。 | [配对图](../../evidence/aa/aaef5fdf8ba3db9c501701b013fa690e8efba433a17ff6f465647a90e356479e.png) |
| 5.15.2 | qml | Image | ✅ | 蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。 11-27 在控件目录及独立 Qt Quick 窗口补验真实照片。本地 JPEG 与远端 PNG 可见，远端失败后本地照片仍可见。 | [配对图](../../evidence/f9/f978ff82f7471680a59fcd1ad2abb923c86b11857b7388effbd1faf8d1a0b900.png) |
| 5.15.2 | qml | BorderImage | ✅ | 蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。 | [配对图](../../evidence/97/972c5e6b85c439d18cbc732d7277c96f49473d0f425e5a65968c005fd6591165.png) |
| 5.15.2 | qml | AnimatedImage | ✅ | 蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。 | [配对图](../../evidence/44/44d8ba6f1c34cf89a7abe246b81e9a19cd23a22ebf72db635cb196711a55244f.png) |
| 5.15.2 | qml | AnimatedSprite | ✅ | 当前帧的橙色精灵出现在对应位置。 | [配对图](../../evidence/c1/c12b6ef81013f579c1af872576825f1426cdd2f38165a0405681aa048937ae32.png) |
| 5.15.2 | qml | SpriteSequence | ✅ | 当前帧的蓝色精灵出现在对应位置。 | [配对图](../../evidence/d8/d8c2ab8552d405b0f9b76229d9c0aa3591ee131a76df71ed634b58dcd209b77b.png) |
| 5.15.2 | qml | ShaderEffectSource | ✅ | Texture 正文和蓝色内容已有对应元素；位置偏移保留为备注，不阻碍本轮通过。 | [配对图](../../evidence/cd/cd00ab65629c1d0eefff5b7db0f0b78d1d666686859bc67c701ef4aadb2e89f0.png) |
| 5.15.2 | qml | ShaderEffect | ✅ | Qt 5 的蓝色着色输出、Qt 6 的蓝橙双色着色输出分别与各自原图对应。 | [配对图](../../evidence/fc/fc877f30f87ab4a373c8150c28f7df2f94f44f6e49b24f4ee3a382ad3753180c.png) |
| 5.15.2 | qml | Window | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/9d/9d56e4712e12c29ec902c6d4badfb930a59c1193a7697c02c9aff690831b5ab8.png) |
| 5.15.2 | qml | ApplicationWindow | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/73/73e9bd0c14b88d7c6e140969c3dd7974d8aa893ac7ab496eb47ea15ed71566a8.png) |
| 6.8.3 | widgets | QCommandLinkButton | ✅ | 最终复采的 Next action 与箭头已生成；描述正文和排版存在差异，保留备注。 | [配对图](../../evidence/da/da61362d30f7657e6ae6368638a9538a41d1136bced86ecbba7016434b1d0733.png) |
| 6.8.3 | widgets | QFontComboBox | ✅ | 字体名称 Arial 已生成。 | [配对图](../../evidence/f7/f75bd86e387b966f5ebe1a27e44c81af5efb2377b4d12e4607909adcaa3471d0.png) |
| 6.8.3 | widgets | QKeySequenceEdit | ✅ | 快捷键正文 Ctrl+Shift+K 已生成。 | [配对图](../../evidence/1b/1b2fd9d603b73b56108602214906faaf813b3cd699ff1c7c50b11ad292215894.png) |
| 6.8.3 | widgets | QColumnView | ✅ | 父列条目与 Child column 正文已生成。 | [配对图](../../evidence/94/9476669667d9c623027b7ea29c5d6cd5a054a60d1f19530e2e12b6dc5ae2e788.png) |
| 6.8.3 | widgets | QUndoView | ✅ | 两条撤销记录正文已生成。 | [配对图](../../evidence/ad/ada274571afe35ad0990e17b32762bc314ea21e712e003e91ef17ef0a46ad4eb.png) |
| 6.8.3 | widgets | QDialog | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../../evidence/2a/2a96b8f51f76b3489d2d5cc3c1126503502dc24c459fc261c1be4ed4503a9b89.png) |
| 6.8.3 | widgets | QColorDialog | ✅ | 颜色格、色相渐变、亮度条和当前颜色样块均可见，旁边的输入框单独映射。 | [配对图](../../evidence/aa/aa675d56b64add11894d9d9ca581078807d29ebc9669c6a4d1f8214aae1627de.png) |
| 6.8.3 | widgets | QFontDialog | ✅ | 字体、样式、字号列表及预览文字已生成。 | [配对图](../../evidence/ee/eeda8b3c49a520ef54b6b1c0372b74b13ee3aa8234da5d8b6c7630ca29ebe5fc.png) |
| 6.8.3 | widgets | QFileDialog | ✅ | 合成目录、sample.txt 条目、文件名和操作按钮已生成；不是用户目录内容。 | [配对图](../../evidence/e2/e2185de21ddc25e38d9d3c468ddb1612c20d43fd3fd50925a2082dc3f01bd65b.png) |
| 6.8.3 | widgets | QInputDialog | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../../evidence/ad/ad55f7c86aa674f4a43a7d62b98a2256af8e62abcc57f738e3f411b46287e85b.png) |
| 6.8.3 | widgets | QMessageBox | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../../evidence/04/041679a5a049c58c6737e01d62969a5564d84445bd45235f48f6dcc1c8bc20a7.png) |
| 6.8.3 | widgets | QErrorMessage | ✅ | 正文及确认/取消按钮已有对应元素。 | [配对图](../../evidence/a1/a1eeef2638bcb46633ab21128efb314f5937abca86581f2451c8486dfa913f51.png) |
| 6.8.3 | widgets | QProgressDialog | ✅ | 任务文字、45% 进度和取消按钮已生成。 | [配对图](../../evidence/99/99cd2797ace9b99c0a9afb154cab5738ca08b2090a53506dfa06572863da57ed.png) |
| 6.8.3 | widgets | QWizardPage | ✅ | 当前向导页的标题/选项或正文已生成；仅判断截图可见部分。 | [配对图](../../evidence/b9/b9414e2a4667367f13d46a050e96296b52fc2a383f6bc23bdb7737ee7533b6f6.png) |
| 6.8.3 | widgets | QWizard | ✅ | 当前向导页的标题/选项或正文已生成；仅判断截图可见部分。 | [配对图](../../evidence/24/24d8fcb905c0d2de6a54c510c29e613d7834f0237b8352200842908fdfc76528.png) |
| 6.8.3 | widgets | QMainWindow | ✅ | 菜单、中央内容及状态正文已生成。 | [配对图](../../evidence/5c/5c7bf4376a794977c96795ef82b2b9895384730c69f92afa0dfd68ee760dee58.png) |
| 6.8.3 | widgets | QDockWidget | ✅ | 停靠内容及按钮有对应元素；Dock title 未呈现，记为本例的内容差异。通过范围是内容容器，不代表标题完整。 | [配对图](../../evidence/38/386eaf09ab0b9437b24ac760f2aa7ef1eb6c58363ca02ad7f65f7256e18dd4ac.png) |
| 6.8.3 | widgets | QMdiArea | ✅ | 子窗口正文已有对应元素；标题栏、窗口按钮未还原，记为备注。通过范围是可见内容容器。 | [配对图](../../evidence/e3/e3fd43e73360805122092d94624cce55d7f9a21615d179166e8894664647cd64.png) |
| 6.8.3 | widgets | QMdiSubWindow | ✅ | 子窗口正文已有对应元素；标题栏、窗口按钮未还原，记为备注。通过范围是可见内容容器。 | [配对图](../../evidence/5e/5ea9faab5c1fd4f3e11ccc98ff48810ff14f23ff64e43b1de4d92dda5334095c.png) |
| 6.8.3 | widgets | QToolBar | ✅ | Open / Save 操作正文已生成。 | [配对图](../../evidence/97/97f1b940d7207d57d5e51ef97ede130efede81bc75c7021bed917b89a554f16d.png) |
| 6.8.3 | widgets | QSplitterHandle | ✅ | 蓝色分隔手柄有对应可见元素；样例显式设置 Window 调色板蓝色以便观察。 | [配对图](../../evidence/3e/3e8ba661bf623a9130bff07448255e6f66896b215fbc25b20aa8f0cd2d12597e.png) |
| 6.8.3 | widgets | QSizeGrip | ✅ | 抓手点阵在与原图相同的位置可见。 | [配对图](../../evidence/08/082a20d38ba68f8fd42ac8f111d90ac495e69bd50c8dd4e053763f1f7cb0fefd.png) |
| 6.8.3 | widgets | QRubberBand | ✅ | 矩形选区的边缘与填色可见。 | [配对图](../../evidence/86/86d24be5c5c7e05f949d6eaef8e88b09558122c14b14597c03e49a3e355c8021.png) |
| 6.8.3 | widgets | QFocusFrame | ✅ | 焦点目标四周的独立外框可见。 | [配对图](../../evidence/bc/bcfe7b3d9b016eea94c3b53ec3e66010745622c6f0bed451250a77a816c6b5b6.png) |
| 6.8.3 | widgets | QSplashScreen | ✅ | 蓝色启动图及白色 Loading fixture 提示可见。 | [配对图](../../evidence/63/63fa97bdf4688f988e61e88c78db77f5ebe91a4f702549273e34eeed0b6532ef.png) |
| 6.8.3 | widgets | QPrintDialog | — | Windows 负责绘制此原生对话框，Qt 对象自身无可验收界面，排除于 Qt 控件覆盖率。 | 无配对图 |
| 6.8.3 | widgets | QPageSetupDialog | — | Windows 负责绘制此原生对话框，Qt 对象自身无可验收界面，排除于 Qt 控件覆盖率。 | 无配对图 |
| 6.8.3 | widgets | QPrintPreviewWidget | ✅ | 原图与回放的白色预览页和蓝色矩形出现在相同位置。文字或图片遮罩启用时，预览区域显示占位。 | [配对图](../../evidence/91/91d24010aaea0a3ad9a163443ab37f9e531ad9414d4e177dbbd1be4e4c458d3c.png) |
| 6.8.3 | widgets | QPrintPreviewDialog | ✅ | 原图与回放的白色预览页和蓝色矩形出现在相同位置。文字或图片遮罩启用时，预览区域显示占位。 | [配对图](../../evidence/f1/f146ccb137320d473f1e93bc4ef1ebfb5b48634829e5ea7dcd99d8944c52feec.png) |
| 6.8.3 | widgets | QSvgWidget | ✅ | 矢量图绘制出的蓝底、黄色圆形可见。 | [配对图](../../evidence/af/af8ac1ed058284093394c9323b49c770f88166fd4237da00782604a3df064d26.png) |
| 6.8.3 | widgets | QQuickWidget | ✅ | 嵌入的 Quick 场景按元素回放，浅蓝色背景和中央 Quick widget content 均可见。 | [配对图](../../evidence/05/0540b089ff8a4a8ca8f9356ee242c5280642a919cfbfdee3949a9a8aa5973c3e.png) |
| 6.8.3 | widgets | QWebEngineView | ✅ | 真实页面 SDK Webview Demo 的导航、双栏与按钮在同一宿主区域可见。文字与图片按采集策略遮罩。单独使用 QWidget 静态采集时网页内容缺失。 | [配对图](../../evidence/8e/8e378e332f3512a506671a303944917869b296d7a8cd1b1c7005702b5fe31cf9.png) |
| 6.8.3 | widgets | QOpenGLWidget | ✅ | 蓝色绘制面及中央 OpenGL content 在同一位置可见。 | [配对图](../../evidence/ec/ecc229ad683a68ee960abc7cedb2c2ac82638f50842fdd44b5e77390659f6c23.png) |
| 6.8.3 | widgets | QRhiWidget | ✅ | Qt 6 RHI 场景的蓝色绘制区域可见。 | [配对图](../../evidence/6c/6c8c083cb4879323ee0a5bbe5fb10c06b82fa46864a674338634fa9a2038308b.png) |
| 6.8.3 | qml | Item | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/a9/a9b3d2ab9c9ef42193b80d451a7c24ab147d7c1655d4ef0a770bfcb62beb61af.png) |
| 6.8.3 | qml | Row | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/17/17a3d3e16ac58bf6ac26b63fb6c2e4eacad1d5cbf8fd9f57cbfc91fac88e1de5.png) |
| 6.8.3 | qml | Column | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/ca/ca1960716d3f8c7c059c4ba89d887595b66b185a965dde97a7bb39b7c9edeff6.png) |
| 6.8.3 | qml | Grid | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/9a/9a770440e9fb67e9cb5b108624ea3866c121674f1b8f41257af34ac122d33abd.png) |
| 6.8.3 | qml | Flow | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/af/afa03b69a98ab40e3c7647384c63ad06f9dec517aa3ee65a4b616861cf040161.png) |
| 6.8.3 | qml | Flickable | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/f1/f1a42a1068f8f95d71e3e26a1d3b0ed8e5776500e1ae9f3159ff1d35f340f808.png) |
| 6.8.3 | qml | Flipable | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/94/945bbf8600a8df6cfb9a825d64a38b1d7d35c5a18cc71df781f3f27ca46c1e35.png) |
| 6.8.3 | qml | Page | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/c4/c45f2c5e3d90a141d0ca4efa92e4a55f8a7aa821d8eb9c7b9f451a7285f52228.png) |
| 6.8.3 | qml | Drawer | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/5b/5b62923e65387b14602cdb124a84c8a58132cf25f3293c64010a715ecc10bbc7.png) |
| 6.8.3 | qml | SplitView | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/78/7816276fc31bec0c6d56cd9c9d4e69ce489f0203f00d85a4b5d8bed90493a336.png) |
| 6.8.3 | qml | MenuBar | ✅ | File / Edit 或 File menu 菜单文字已有对应元素。 | [配对图](../../evidence/0f/0f1476cfd488adc914c7865150b119d50bb4b79eb56db2daf41e22f9e44300c6.png) |
| 6.8.3 | qml | MenuBarItem | ✅ | File / Edit 或 File menu 菜单文字已有对应元素。 | [配对图](../../evidence/12/12a440afff3e81be7bd53e4f18ded88bf2ea2d2078cfb7c9ebef82764950379b.png) |
| 6.8.3 | qml | TextEdit | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/21/214fc068fcfb7b2e631eead06eda87bb72e64919002e46d2b52c3afaf66923f4.png) |
| 6.8.3 | qml | TextInput | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/cc/ccff6e3a17034c11207c5bf773b6a2505d7e1872911f3c0fdbbfd297652aa0b8.png) |
| 6.8.3 | qml | PathView | ✅ | 正文已生成；字体及位置差异不阻碍通过。 | [配对图](../../evidence/be/beda4b9e331fe4ab67109adccfa5345f89f5afdc8ef7397a9d9b96e3d00bc668.png) |
| 6.8.3 | qml | TableView | ✅ | 表格正文和对应单元格区域已生成。 | [配对图](../../evidence/ff/ffc6f832349d36388b188721d6db68c12c5396996c5c718cb6b2fdfcc12b60d7.png) |
| 6.8.3 | qml | HorizontalHeaderView | ✅ | 横向一行仅显示 record-0 至 record-3。原图与回放均呈现深色渐变背景。回放字号仍略小。 | [配对图](../../evidence/de/de588c2929399026895f8badd53affa613c1830bc1f67307eb13b892bb5df6a2.png) |
| 6.8.3 | qml | VerticalHeaderView | ✅ | 纵向一列仅显示 record-0 至 record-3。原图与回放均呈现深色渐变背景。回放字号仍略小。 | [配对图](../../evidence/29/296e95a1f32b610290ace47f98a378ca3039dec45586984f4444d78af19f37f2.png) |
| 6.8.3 | qml | Image | ✅ | 蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。 11-27 在控件目录及独立 Qt Quick 窗口补验真实照片。本地 JPEG 与远端 PNG 可见，远端失败后本地照片仍可见。 | [配对图](../../evidence/91/91829b2809a9f1cdb31d3a353384bd1bcbbe24820e0f69f65b46e6a62f6ed629.png) |
| 6.8.3 | qml | BorderImage | ✅ | 蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。 | [配对图](../../evidence/b3/b381451b4ebda2a1ab4daa3117f1519044fe300e3192b95919ef0a9946126a0c.png) |
| 6.8.3 | qml | AnimatedImage | ✅ | 蓝/橙图片内容或红色 GIF 当前帧已生成；使用合成图片 Allow 策略，不验证动画。 | [配对图](../../evidence/44/44d8ba6f1c34cf89a7abe246b81e9a19cd23a22ebf72db635cb196711a55244f.png) |
| 6.8.3 | qml | AnimatedSprite | ✅ | 当前帧的橙色精灵出现在对应位置。 | [配对图](../../evidence/c1/c12b6ef81013f579c1af872576825f1426cdd2f38165a0405681aa048937ae32.png) |
| 6.8.3 | qml | SpriteSequence | ✅ | 当前帧的蓝色精灵出现在对应位置。 | [配对图](../../evidence/f3/f3672d7144605638acc0f3b4264711d718a95d6186f4af0a0251007897ca417c.png) |
| 6.8.3 | qml | ShaderEffectSource | ✅ | Texture 正文和蓝色内容已有对应元素；位置偏移保留为备注，不阻碍本轮通过。 | [配对图](../../evidence/b5/b5cdcb2f12bb11d6cd138889008928fb8995c10b294c112ca31f33bb63526d1c.png) |
| 6.8.3 | qml | ShaderEffect | ✅ | Qt 5 的蓝色着色输出、Qt 6 的蓝橙双色着色输出分别与各自原图对应。 | [配对图](../../evidence/39/39e87cb3076c01ea5f27b361293d871614d8e1cbb094c6e2c68bd60966f13f52.png) |
| 6.8.3 | qml | DayOfWeekRow | ✅ | 星期、周数或日期网格文字已生成。 | [配对图](../../evidence/ce/ceabc7a5c49a178a988e39dfe3f7aeaa0ae8aa2f61f34900c12f8d32a8121470.png) |
| 6.8.3 | qml | WeekNumberColumn | ✅ | 星期、周数或日期网格文字已生成。 | [配对图](../../evidence/d9/d9f50e9c1945fd63d26249f497d07e2cb7d07b2f8afd083f8c4023020e376f1a.png) |
| 6.8.3 | qml | MonthGrid | ✅ | 原图和回放均只显示 1–30 日，网格上方没有年月标题。 | [配对图](../../evidence/70/709d742a7e7ffc44d976a5f249be2915a4958510c95c0c69b2058534cd989716.png) |
| 6.8.3 | qml | TreeView | ✅ | 树条目和展开指示区域已有对应元素；本轮不判断全部树层级与交互。 | [配对图](../../evidence/d6/d6bb820ba7d8560199679ef9d0cb22acd4c8eff891a3d39040f2b433ac300f3a.png) |
| 6.8.3 | qml | TreeViewDelegate | ✅ | 可见树行的文字与展开指示在回放中有对应元素，字号和指示图形有差异。 | [配对图](../../evidence/f9/f9f02fb066aa721f8174fb5bb99852e88edd6d2c3a23aac51f1d34a545abb456.png) |
| 6.8.3 | qml | SelectionRectangle | ✅ | 拖选后蓝色选区和左上、右下两个手柄在原图与回放中均可见。 | [配对图](../../evidence/09/09f676d5702c5b13256ac581893ee52745418bc2917328d92a739a6491b546d9.png) |
| 6.8.3 | qml | WindowContainer | ✅ | 嵌入的 QQuickWindow 在父窗口对应位置呈现浅蓝背景及 Embedded window 正文。 | [配对图](../../evidence/ec/eccf179eb6500cc920ef2641dddb70053c8d6a49ec969269bc78af4de778cf63.png) |
| 6.8.3 | qml | Window | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/80/800c99f6cfff378c0bfe4461e50f5187980ec833b0ad0ab57f0df1aa02427cc8.png) |
| 6.8.3 | qml | ApplicationWindow | ✅ | 布局中的内容区域、矩形或文字已生成；本轮只检查可见状态。 | [配对图](../../evidence/6d/6daa6838574e48c3337bfa224f5b4523f877fdd170975fe85f5fcff49c5eb2c4.png) |
| 5.15.2 | qml | DayOfWeekRow | ✅ | Sun 到 Sat 七个标签均可见，回放字号略小。 | [配对图](../../evidence/df/df38451c4d45b6f8beb7911c2f85529815915f1507478266fe1b1e924891354b.png) |
| 5.15.2 | qml | MonthGrid | ✅ | 原图和回放均只显示 1–30 日，网格上方没有年月标题。 | [配对图](../../evidence/91/916c2ed718a7379a9af28696493e90ab902fe6de8a660ac43a516e3806fdc0e6.png) |
| 5.15.2 | qml | WeekNumberColumn | ✅ | 六行周数 43–48 在原图与回放中均按序可见。 | [配对图](../../evidence/e6/e668e4364d7fbb46f34622aa7f27bedd93fe432e762ebc8bbcc3c10175c681e6.png) |
| 6.8.3 | widgets | QVideoWidget | 暂不支持 | 播放到 1.6 秒时原图有蓝橙画面，SDK 只生成三个形状，回放没有视频帧。原安装缺模块，实测使用工作树内相同版本组件。 | [配对图](../../evidence/e9/e97f6b1ae449ba5df57a437cda9104a0eb796438c4640279ec1c2ea3f1f22933.png) |
| 5.15.2 | qml | TreeView | ✅ | 展开后五行文字各显示一次，Tree child、record-2 的交替行底色可见。文字遮罩下五行原文均不可见。展开箭头仍缺失。 | [配对图](../../evidence/45/4588dbb5d1f4ac172bcd6736a946c481b865330dd0de14052ecda82d19419549.png) |