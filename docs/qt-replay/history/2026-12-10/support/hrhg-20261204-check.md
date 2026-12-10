# 好人好股模拟程序功能回归检查

独立 DataWay 实传轮 hrhg-85d7f377-30ba-4903-bc5a-eeb74afe78e3。RUM 4 批、Log 4 批，最近 HTTP 分别为 200 和 200。Replay 16 批成功。行情服务 Trace 1 个 span，HTTP 200。下列逐项截图与可解包证据取自同版本的回环轮。

运行标识 hrhg-6d7175fb-687c-4173-be21-aa5a6b5dad3c。Qt 5.15.2，Windows 64 位。完成 21/21 项业务操作。

清单共 71 项，缺少 0 项。按控件与状态组合共 193 条检查，其中原生通过 166 条，遮罩通过 1 条，网页 DOM 通过 2 条，失败 24 条，其他待验 0 条。

RUM、Log 使用本机回环接收器。RUM 最近一次 HTTP 200，成功批次 3。Log 最近一次 HTTP 200，成功批次 3。Replay 成功批次 16。

行情服务收到 1 个带 traceparent 的请求。本轮未取得 tracing 接收回执。

业务遥测检查发现 5 个问题。Scene view, action or log association changed: floating；Scene view, action or log association changed: components-redocked；Scene view, action or log association changed: status-dialog；Scene view, action or log association changed: risk；Scene view, action or log association changed: risk-scroll

每一行对应模拟程序当时可见的控件或区域。原图与 SDK 图元取自同一次操作。回放图由 Web Console 转换器离线渲染。检查结论限于该行断言。业务类名来自参考应用清单，实机 x86、CEF、Qtitan 的表现仍需独立验证。

[findings.md](hrhg-20261204-findings.md) · [run.json](../../../evidence/c1/c1746b0bff816e8f70e3b972da6002a994c322254e969a2beae7f9eac78ec6f3.json) · [hrhg-replay-check.json](../../../evidence/4b/4b1bd7aaff8a538be6ac936acb86877de2550c45ae4811d650413ce5fb821866.json) · [telemetry.json](../../../evidence/75/75a5a5d79be2061d4760a9ad0521efa0583a473e758463dbd78335dd2727e2d7.json) · [offline-intake.json](../../../evidence/96/96cd0f433b3f05d622eefe7f5d505701ec99f1683e6c63893010f35eb75e03aa.json) · [risk-dom.html](hrhg-20261204-risk-dom.html) · [web-check.json](../../../evidence/aa/aaa43a91a3ab1aab0d0901b3f92dac0ce560306402c79e15741c2898e085a726.json) · [web-records.json](../../../evidence/04/046a63869e7dbdc62b00f3d9a53ef521e9b90d9195ef792f20ba5e2ff201e2f0.json) · [dataway-run.json](../../../evidence/1e/1e44d87e883c5e300ca4cf8ca5fab6898f8da5d76abad4c318bc1e5b62888d75.json) · [dataway-telemetry.json](../../../evidence/d0/d047cb8137676f8e9480a146411b2fa9ac70228a9c62e584c3cd9aa90d43032c.json) · [dataway-trace-upload.json](../../../evidence/bf/bf33292ec7f14ba2822b95dde2e6a49bd69ede92d5cb9da63d5d03144d340a4e.json)

## 场景与控件

### market · 浏览沪深行情和四个指标

[Qt 原图](../../../evidence/f7/f7399bffca49f1138bc05ec82e14420b016f2b860cdf1d284dc589c2e7752709.png) · [Web Console 回放图](../../../evidence/8f/8ffb89152429788715956860799ab3e772bfd381e54bb3e125a2ebde4c7a57a7.png) · [SDK 图元](../../../evidence/a4/a43b7af4c6c0c2406355f22465617309c81f6ca2647aa4cc349fde2ded30e828.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CBaseChartPanel | 通过 | interior-graphic |  |  |
| CLayoutView | 通过 | visible-text | 600000 / 浦发银行 / 沪深 A 股 |  |
| CMainFrame | 通过 | visible-text | 行情 / 浦发银行 / 上证指数 |  |
| CMainFrameClient | 通过 | visible-text | 盯盘宝 / 沪深 A 股 / 浦发银行 |  |
| CStockCaptionBar | 通过 | visible-text | 600000 / 浦发银行 |  |
| CSubMenuBar | 通过 | visible-text | 行情 / 选股 / 交易日历 |  |
| ConnectionStatusWidget | 通过 | visible-text | 行情已连接 |  |
| CustomPanelTabWidget | 通过 | visible-text | 指标 / 体系 / VOL / MACD |  |
| LeftMenu | 通过 | visible-text | 盯盘宝 / 异动宝 / 市场热点 |  |
| MarketLiveChartWidget | 通过 | interior-graphic |  |  |
| QFrame | 通过 | visible-text | 600000 / 沪深 A 股 |  |
| QHeaderView | 通过 | visible-text | 代码 / 名称 / 涨幅 / 现价 / 总股本 |  |
| QLabel | 通过 | visible-text | 上证指数 3281.12 / +0.64% / 3286 亿 |  |
| QListWidget | 通过 | visible-text | 盯盘宝 / 异动宝 / 市场热点 |  |
| QMainWindow | 通过 | visible-text | 行情 / 浦发银行 / 上证指数 |  |
| QSplitter | 通过 | splitter-handle-and-adjacent-panes |  |  |
| QStackedWidget | 通过 | visible-text | 600000 / 浦发银行 / 沪深 A 股 |  |
| QStatusBar | 通过 | visible-text | 已连接 / 投资需谨慎 |  |
| QTabBar | 通过 | tab-labels-and-active-tab | 沪深 A 股 / 创业板 |  |
| QTabWidget | 通过 | visible-text | 指标 / 体系 / VOL / MACD |  |
| QTableCornerButton | 通过 | control-geometry |  |  |
| QTableView | 失败 | visible-cell-values-selection-and-colors | 600000 / 浦发银行 / +1.28% / 12.80 / 87 亿 | selected-fill-differs-r0-c0 · selected-fill-differs-r0-c1 · selected-fill-differs-r0-c2 · selected-fill-differs-r0-c3 · selected-fill-differs-r0-c4 |
| QToolBar | 通过 | visible-text | 首页 / 板块 / 个股 / 自选 |  |
| QWidget | 通过 | visible-text | 盯盘宝 / 沪深 A 股 / 浦发银行 |  |
| R01 | 通过 | tab-labels-and-active-tab | 行情 / 选股 / 交易日历 |  |
| R02 | 通过 | visible-text | 首页 / 板块 / 个股 / 自选 |  |
| R03 | 通过 | visible-text | 盯盘宝 / 异动宝 / 市场热点 |  |
| R04 | 失败 | visible-cell-values-selection-and-colors | 600000 / 浦发银行 / +1.28% / 12.80 / 87 亿 | selected-fill-differs-r0-c0 · selected-fill-differs-r0-c1 · selected-fill-differs-r0-c2 · selected-fill-differs-r0-c3 · selected-fill-differs-r0-c4 |
| R05 | 通过 | interior-graphic |  |  |
| R06 | 通过 | interior-graphic |  |  |
| R07 | 通过 | interior-graphic |  |  |
| R08 | 通过 | interior-graphic |  |  |
| R09 | 通过 | tab-labels-and-active-tab | 沪深 A 股 / 创业板 |  |
| R10 | 通过 | tab-labels-and-active-tab | 指标 / 体系 / VOL / MACD |  |
| R11 | 通过 | visible-text | 上证指数 3281.12 / +0.64% / 3286 亿 |  |
| R12 | 通过 | visible-text | 模拟行情 / 投资需谨慎 |  |
| ZhSimpleChart | 通过 | interior-graphic |  |  |
| ZhTableHeaderView | 通过 | visible-text | 代码 / 名称 / 涨幅 / 现价 / 总股本 |  |
| ZhTableView | 失败 | visible-cell-values-selection-and-colors | 600000 / 浦发银行 / +1.28% / 12.80 / 87 亿 | selected-fill-differs-r0-c0 · selected-fill-differs-r0-c1 · selected-fill-differs-r0-c2 · selected-fill-differs-r0-c3 · selected-fill-differs-r0-c4 |

### toolbar-menu · 展开板块工具菜单

[Qt 原图](../../../evidence/9c/9c4a4b94125e4732327d1afb12f366440e0edb99ff3b4cc79fff95f9a5e2cf6d.png) · [Web Console 回放图](../../../evidence/bf/bfda489939d0a30d807e287e30a31826bdb8148eddd414d15935f31c80691833.png) · [SDK 图元](../../../evidence/ae/aea55f2dd116e44350b5cabd1ed0028baa68ea8936f23cf57ec9b26084605e6b.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| R02 | 通过 | visible-text | 沪深 A 股 / 创业板 |  |
| R05 | 通过 | interior-graphic |  |  |
| R06 | 通过 | interior-graphic |  |  |
| R07 | 通过 | interior-graphic |  |  |
| R08 | 通过 | interior-graphic |  |  |

### market-resized · 缩小主窗并拖动行情分隔条

[Qt 原图](../../../evidence/a7/a71d372f3c700780b42d53dfd93b1302640863d9cb6fe906ad10f55b046dc8e7.png) · [Web Console 回放图](../../../evidence/11/11ea8ca959480d7b8db6b595a1a74abf19a3dc50e53ee59bde6521da6636f515.png) · [SDK 图元](../../../evidence/62/62e6e305b36bceda3f456bd1c5e40f1135955ab6bb4bc0ff360e0df8a1d6d3e1.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CLayoutView | 通过 | visible-text | 浦发银行 / 沪深 A 股 |  |
| CMainFrame | 通过 | visible-text | 行情 / 浦发银行 / 上证指数 |  |
| CMainFrameClient | 通过 | visible-text | 行情 / 沪深 A 股 / 浦发银行 |  |
| QSplitter | 通过 | splitter-handle-and-adjacent-panes |  |  |

### market-sorted · 按涨幅降序排列沪深报价

[Qt 原图](../../../evidence/eb/eb8b77b98a14e3900c868db8aa943d35c6f6de670dc9f825ca47887c734106c0.png) · [Web Console 回放图](../../../evidence/2f/2f4cb72b60f5fd3099b358ce168a72447e27ff8e2dd0a6fbd54bf338ef558715.png) · [SDK 图元](../../../evidence/02/022ce17e12a44851fb64ff25b8defc550095b97158926fb1e386346b2e235253.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CStockCaptionBar | 通过 | visible-text | 601011 / 模拟11号 / 19.73 |  |
| QHeaderView | 失败 | sorted-header-and-indicator | 代码 / 涨幅 / 现价 | missing-sort-indicator |
| QScrollBar | 通过 | scroll-track-and-handle |  |  |
| QTableView | 失败 | visible-cell-values-selection-and-colors | 601011 / 模拟11号 / +2.13% / 19.73 / 98 亿 | selected-fill-differs-r0-c0 · selected-fill-differs-r0-c1 · selected-fill-differs-r0-c2 · selected-fill-differs-r0-c3 · selected-fill-differs-r0-c4 |
| R04 | 失败 | visible-cell-values-selection-and-colors | 601011 / 模拟11号 / +2.13% / 19.73 / 98 亿 | selected-fill-differs-r0-c0 · selected-fill-differs-r0-c1 · selected-fill-differs-r0-c2 · selected-fill-differs-r0-c3 · selected-fill-differs-r0-c4 |
| R05 | 通过 | interior-graphic |  |  |
| R06 | 通过 | interior-graphic |  |  |
| R07 | 通过 | interior-graphic |  |  |
| R08 | 通过 | interior-graphic |  |  |
| R09 | 通过 | tab-labels-and-active-tab | 沪深 A 股 |  |
| ZhTableHeaderView | 失败 | sorted-header-and-indicator | 代码 / 涨幅 / 现价 | missing-sort-indicator |
| ZhTableView | 失败 | visible-cell-values-selection-and-colors | 601011 / 模拟11号 / +2.13% / 19.73 / 98 亿 | selected-fill-differs-r0-c0 · selected-fill-differs-r0-c1 · selected-fill-differs-r0-c2 · selected-fill-differs-r0-c3 · selected-fill-differs-r0-c4 |

### market-scroll · 滚动报价并选中另一只股票

[Qt 原图](../../../evidence/9a/9a6b32348cde21a4d372a7d11374aa67eadbee315eb0e92720ee96061516116a.png) · [Web Console 回放图](../../../evidence/71/71c0cd604f9464e973e1d0391774b552c54970b7f3adc585867bec3e7e5c30be.png) · [SDK 图元](../../../evidence/bc/bc3d34f8de357356e90cf7eee1a1440a97c55999072404a5a870ba4eddacd47a.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CStockCaptionBar | 通过 | visible-text | 600000 / 浦发银行 / 12.80 |  |
| QScrollBar | 通过 | scroll-track-and-handle |  |  |
| QTableView | 失败 | visible-cell-values-selection-and-colors | 600000 / 浦发银行 / +1.28% / 12.80 / 87 亿 | selected-fill-differs-r24-c0 · selected-fill-differs-r24-c1 · selected-fill-differs-r24-c2 · selected-fill-differs-r24-c3 · selected-fill-differs-r24-c4 |
| R04 | 失败 | visible-cell-values-selection-and-colors | 600000 / 浦发银行 / +1.28% / 12.80 / 87 亿 | selected-fill-differs-r24-c0 · selected-fill-differs-r24-c1 · selected-fill-differs-r24-c2 · selected-fill-differs-r24-c3 · selected-fill-differs-r24-c4 |
| R05 | 通过 | interior-graphic |  |  |
| R06 | 通过 | interior-graphic |  |  |
| R07 | 通过 | interior-graphic |  |  |
| R08 | 通过 | interior-graphic |  |  |
| R09 | 通过 | tab-labels-and-active-tab | 沪深 A 股 |  |
| ZhTableView | 失败 | visible-cell-values-selection-and-colors | 600000 / 浦发银行 / +1.28% / 12.80 / 87 亿 | selected-fill-differs-r24-c0 · selected-fill-differs-r24-c1 · selected-fill-differs-r24-c2 · selected-fill-differs-r24-c3 · selected-fill-differs-r24-c4 |

### market-switch · 切换创业板并刷新报价

[Qt 原图](../../../evidence/26/2634d2f728397c49cb1be20b4b2b3e41b69fb0b8f4d39d00a7128f32ac47167f.png) · [Web Console 回放图](../../../evidence/f9/f9b41ae737dc7ed4da15247de9d023a25de1418c0e7408c8a40dd8ef59ffa357.png) · [SDK 图元](../../../evidence/98/989d013a87572ed9f906282dad9278b79c5a1cce1641652acba6cfeb057f9ba5.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CStockCaptionBar | 通过 | visible-text | 300750 / 宁德时代 / 298.50 |  |
| QScrollBar | 通过 | scroll-track-and-handle |  |  |
| QTableView | 失败 | visible-cell-values-selection-and-colors | 300750 / 宁德时代 / +1.28% / 298.50 / 87 亿 | selected-fill-differs-r0-c0 · selected-fill-differs-r0-c1 · selected-fill-differs-r0-c2 · selected-fill-differs-r0-c3 · selected-fill-differs-r0-c4 |
| R04 | 失败 | visible-cell-values-selection-and-colors | 300750 / 宁德时代 / +1.28% / 298.50 / 87 亿 | selected-fill-differs-r0-c0 · selected-fill-differs-r0-c1 · selected-fill-differs-r0-c2 · selected-fill-differs-r0-c3 · selected-fill-differs-r0-c4 |
| R05 | 通过 | interior-graphic |  |  |
| R06 | 通过 | interior-graphic |  |  |
| R07 | 通过 | interior-graphic |  |  |
| R08 | 通过 | interior-graphic |  |  |
| R09 | 通过 | tab-labels-and-active-tab | 创业板 |  |
| ZhTableView | 失败 | visible-cell-values-selection-and-colors | 300750 / 宁德时代 / +1.28% / 298.50 / 87 亿 | selected-fill-differs-r0-c0 · selected-fill-differs-r0-c1 · selected-fill-differs-r0-c2 · selected-fill-differs-r0-c3 · selected-fill-differs-r0-c4 |

### indicators · 切换到指标体系

[Qt 原图](../../../evidence/01/01b91039d945f72082a64a7df212c5b65a72d71db93b2d2609c202a0deaf70a5.png) · [Web Console 回放图](../../../evidence/8e/8e89d513f86e58ad2209a118f1c4e988337c6c356d8d52d42671139099c7e809.png) · [SDK 图元](../../../evidence/0b/0b743fa5402ac798e3611f85a6334b9db96cf75a7c3d3e4fd8353ca05d7a2bbb.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CustomPanelTabWidget | 通过 | visible-text | 指标 / 体系 / 均线体系 / 已保存 |  |
| QPushButton | 通过 | visible-text | 已保存 |  |
| QTabWidget | 通过 | visible-text | 指标 / 体系 / 均线体系 / 已保存 |  |
| R10 | 通过 | tab-labels-and-active-tab | 指标 / 体系 / 均线体系 / 已保存 |  |

### watchlist-menu · 展开自选策略下拉选项

[Qt 原图](../../../evidence/ee/eeb05f5d235c62b8bbe59f854fb23fc5d41d959cadce557345b70b3856438cc7.png) · [Web Console 回放图](../../../evidence/82/8265f98aaaee1995ef3d450a07fb303ae3f42e214840b48fe6cd3bddf4b46a6a.png) · [SDK 图元](../../../evidence/74/74a6630f74ec134486589450e85ac2ae93f34dabe0bed8ed4b92e5e18f24c1af.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| QComboBox | 通过 | visible-text | 全部策略 / 红利策略 |  |

### watchlist · 选择红利策略并修改自选和提醒

[Qt 原图](../../../evidence/6a/6ac6b0a2278149d8c3a14a7756932ae67c22fdbfb0af999b408046765b2a68ca.png) · [Web Console 回放图](../../../evidence/c8/c8ea410e5771890c5bab145b923358a968757624f3908f59d13d734a3b4a013f.png) · [SDK 图元](../../../evidence/5f/5f6290d06a415410057d7263893ac1b1ae30e88c33084c5a335e4489b1c593fc.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| QComboBox | 通过 | visible-text | 红利策略 |  |
| QLineEdit | 遮罩通过 | password-display-and-no-plaintext |  |  |
| QRadioButton | 通过 | radio-label-and-selection | 仅看关注 |  |
| QStackedWidget | 通过 | visible-text | 仅看关注 / 研究评级 / 600010 |  |
| R01 | 通过 | tab-labels-and-active-tab | 行情 / 选股 |  |
| ZhTableCheckBoxDelegate | 通过 | checked-and-unchecked-cells |  |  |
| ZhTableDelegate | 通过 | visible-text | 600010 |  |
| ZhTableHtmlDelegate | 失败 | rich-text-emphasis | 关注 / 增持 | 缺少“关注” · missing-visible-text · missing-rich-text-emphasis |
| ZhTableSingleButtonDelegate | 失败 | cell-button | 移除 | missing-button-inside-cell |
| ZhTableTextDelegate | 通过 | visible-text | 模拟观察记录 |  |
| ZhTableTextListDelegate | 失败 | multiple-text-parts | 银行 / 红利 | missing-separate-text-items |

### reports · 查看成交报表和行情雷达

[Qt 原图](../../../evidence/1b/1b29cb23220ab561176b539f8292e7482e183d5f884f3ea416645c88995abbd0.png) · [Web Console 回放图](../../../evidence/c5/c50811a84fc3b790fe99d04e348c6e40f24ea1289f533d1a92c49400f5856ed6.png) · [SDK 图元](../../../evidence/85/859089f91f1891da22ad9133f0e2e1d5d1e425ddc6531bf0834e23974875c3d5.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CGridWidget | 通过 | control-geometry |  |  |
| CReportGrid | 通过 | interior-graphic |  |  |
| CReportGridMini | 通过 | interior-graphic |  |  |
| QScrollArea | 通过 | control-geometry |  |  |
| QScrollBar | 通过 | scroll-track-and-handle |  |  |
| R03 | 通过 | visible-text | 市场热点 |  |
| ReportPanel | 通过 | interior-graphic |  |  |

### reports-scroll · 向下查看股票池

[Qt 原图](../../../evidence/65/654436475f0d451f58cbe3d045754852aecb36df3db0104d210c4ff312c8944f.png) · [Web Console 回放图](../../../evidence/a0/a0de5f9e2a87ce4d2109cdb1c2000ab749c761c09aaefe599cf318b85c1b3417.png) · [SDK 图元](../../../evidence/cf/cf5a19527f9fb6ba78d4513fe88526e38351976d1f064b2dbafb8a4810937e35.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CGridWidget | 通过 | control-geometry |  |  |
| MarketRadarTablePanel | 通过 | interior-graphic |  |  |
| QScrollArea | 通过 | control-geometry |  |  |
| QScrollBar | 通过 | scroll-track-and-handle |  |  |
| R03 | 通过 | visible-text | 异动宝 |  |
| XWealth::CStockPoolPanel | 通过 | interior-graphic |  |  |

### components · 展开组件树并调整工作区

[Qt 原图](../../../evidence/ba/baa8f4fefa0a8ec676730dd2dff9e8e8c70e6f102352eb39880cf1f70706dc60.png) · [Web Console 回放图](../../../evidence/be/be76616c438c9f591363a0deed27e1e812a5d49f9320a5187e968d2be26be82c.png) · [SDK 图元](../../../evidence/e8/e8fe51f7e67c84c5617612938be4beb36c2e93d7f736dfea1064793c7a5e874e.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CCustomTreeView | 通过 | expanded-or-collapsed-visible-nodes | 行情布局 / 中央行情表 / 右侧图表 |  |
| CLayoutView | 通过 | visible-text | 布局管理 / 行情布局 |  |
| CMainFrame | 通过 | visible-text | 布局管理 / 组件管理 / 可用组件 |  |
| CPanelCaptionBar | 通过 | visible-text | 组件管理 / 浮动 / 置顶 / 最大化 |  |
| ComponentPanel | 通过 | visible-text | 技术指标 / 市场统计 |  |
| ComponentsTreeView | 通过 | expanded-or-collapsed-visible-nodes | 技术指标 / 分时走势 / 成交量 VOL / 动量 MACD |  |
| CustomPanelMainView | 通过 | visible-text | 组件管理 / 技术指标 |  |
| QTreeView | 通过 | visible-text | 技术指标 / 分时走势 / 成交量 VOL / 动量 MACD |  |
| QTreeWidget | 通过 | visible-text | 行情布局 / 中央行情表 / 右侧图表 |  |

### components-collapsed · 收起组件分类

[Qt 原图](../../../evidence/7e/7ea185c3f0364d5f49f3ffcbf6332cfe9d632a7b3eef5113197c79c7cf651569.png) · [Web Console 回放图](../../../evidence/fb/fba781b5d55a0eeed77aa3362f3f4bcbd6849012b44036bf2165ecd18c8e670f.png) · [SDK 图元](../../../evidence/cc/cc2edec7569d86b696fdc3d58b95dea5289bf621e2f5cefe8a6a82c039d0a04d.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CCustomTreeView | 通过 | expanded-or-collapsed-visible-nodes | 行情布局 |  |
| CLayoutView | 通过 | visible-text | 布局管理 / 行情布局 |  |
| CMainFrame | 通过 | visible-text | 布局管理 / 组件管理 / 可用组件 |  |
| CPanelCaptionBar | 通过 | visible-text | 组件管理 / 浮动 / 置顶 / 最大化 |  |
| ComponentPanel | 通过 | visible-text | 技术指标 / 市场统计 |  |
| ComponentsTreeView | 通过 | expanded-or-collapsed-visible-nodes | 技术指标 / 市场统计 |  |
| CustomPanelMainView | 通过 | visible-text | 组件管理 / 技术指标 |  |
| QTreeView | 通过 | visible-text | 技术指标 / 市场统计 |  |
| QTreeWidget | 通过 | visible-text | 行情布局 |  |

### floating · 浮动组件面板

[Qt 原图](../../../evidence/a4/a439b54f73912cb3c8ce698b5e24fa6f63ca0bb537715b1a0ce4da568d1b4a2c.png) · [Web Console 回放图](../../../evidence/dc/dcab5dc019a28833c9c67d6685ded4a3872702dbaa44a5b09ab4e4ff268ceff2.png) · [SDK 图元](../../../evidence/bc/bc499f0ae64c2f2d3fd8a1b8e5e2ea963e774aa079f6ad3fa506b81c1ab181f9.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CPanelCaptionBar | 通过 | visible-text | 组件管理 / 嵌入 / 置顶 / 最大化 |  |
| ComponentPanel | 通过 | visible-text | 技术指标 / 市场统计 |  |
| ComponentsTreeView | 通过 | expanded-or-collapsed-visible-nodes | 技术指标 / 分时走势 / 成交量 VOL / 动量 MACD |  |
| CustomPanelMainView | 通过 | visible-text | 组件管理 / 技术指标 |  |
| QTreeView | 通过 | visible-text | 技术指标 / 分时走势 / 成交量 VOL / 动量 MACD |  |

### components-redocked · 嵌回组件面板并恢复工作区

[Qt 原图](../../../evidence/82/82e7d36dea6ea7b5792d8745e34411d8317fa2ab8e42654f9c945c08100a9dd2.png) · [Web Console 回放图](../../../evidence/02/028163792c752c94a2fa7170ddb4acf1b4fb74108287a6f09c6bbafe482493dc.png) · [SDK 图元](../../../evidence/11/1109099877997fc796c768b78daad3599f7c4672477c8f73e08f9a719cfeacd9.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CCustomTreeView | 通过 | expanded-or-collapsed-visible-nodes | 行情布局 / 中央行情表 / 右侧图表 |  |
| CLayoutView | 通过 | visible-text | 布局管理 / 行情布局 |  |
| CMainFrame | 通过 | visible-text | 布局管理 / 组件管理 / 可用组件 |  |
| CPanelCaptionBar | 通过 | visible-text | 组件管理 / 浮动 / 置顶 / 最大化 |  |
| ComponentPanel | 通过 | visible-text | 技术指标 / 市场统计 |  |
| ComponentsTreeView | 通过 | expanded-or-collapsed-visible-nodes | 技术指标 / 分时走势 / 成交量 VOL / 动量 MACD |  |
| CustomPanelMainView | 通过 | visible-text | 组件管理 / 技术指标 |  |
| QTreeView | 通过 | visible-text | 技术指标 / 分时走势 / 成交量 VOL / 动量 MACD |  |
| QTreeWidget | 通过 | visible-text | 行情布局 / 中央行情表 / 右侧图表 |  |

### calendar-before · 查看十一月十六日交易事项

[Qt 原图](../../../evidence/94/942c0bbe92d3022aeea65fdbec0f810f6054bdfe1ef9a4a6fc23c6f1f4b966bd.png) · [Web Console 回放图](../../../evidence/c3/c36218d61f018ca728c87cddfe250536e40fc112410193c724beb970c8814730.png) · [SDK 图元](../../../evidence/44/44d110a2825dba3c59ee6d98fd950337b292f50eedc0afd661b3c037dae71ceb.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| QCalendarWidget | 失败 | selected-date-cell | 16 / 21 | selected-date-fill-differs-from-original |
| QTableWidget | 通过 | visible-text | 09:30 / 11/16 开盘竞价 / 15:00 / 收盘复核 |  |
| XWealthUtil::CTableEX | 通过 | visible-text | 09:30 / 11/16 开盘竞价 / 收盘复核 |  |
| ZhCalendarTable | 失败 | selected-date-cell | 16 / 21 | selected-date-fill-differs-from-original |

### calendar · 改选十一月二十日并查看事件

[Qt 原图](../../../evidence/a9/a9e4544e1d6ea89dfcf57780330500819995ae28c1c1182179dc9d669971d1dd.png) · [Web Console 回放图](../../../evidence/b1/b1b99d9b40fb91ce6cdba4f2e0f34050a76c793483330962a8c9d3f9e751703b.png) · [SDK 图元](../../../evidence/83/837ee4d00825d20b9aae3b55f8d82014579316a3c038d1768e30886ac0bc434a.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| QCalendarWidget | 失败 | selected-date-cell | 20 / 21 | selected-date-fill-differs-from-original |
| QTableWidget | 通过 | visible-text | 09:30 / 11/20 开盘竞价 / 15:00 / 收盘复核 |  |
| XWealthUtil::CTableEX | 通过 | visible-text | 09:30 / 11/20 开盘竞价 / 收盘复核 |  |
| ZhCalendarTable | 失败 | selected-date-cell | 20 / 21 | selected-date-fill-differs-from-original |

### status-dialog · 检查行情连接

[Qt 原图](../../../evidence/94/943fcfe67f5273bfee4777191aecc7bfeb42254e1892c1f98e0dcc7ebb2150ed.png) · [Web Console 回放图](../../../evidence/e2/e267aa874445c8dd8c97cc1009d747ad5efa93527e81eb417b9a34e1cc5cc9bb.png) · [SDK 图元](../../../evidence/05/05a3bc3188cd946ca245fbca40b8fe5a409afab7a2071b08676a4dc048b4ad54.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| HQStatusTipDlg | 通过 | visible-text | 已连接 / 2026-11-16 15:00 / 返回行情 |  |

### risk · 打开风险测评

[Qt 原图](../../../evidence/cb/cb482de3e2453cb68a6f6086798735eab196834c1218827e513448431f0f63f8.png) · [Web Console 回放图](../../../evidence/55/55614484aa07c969a75cd5b8456cf6530c6a7a11bcddd02ee2cdaca8634a0651.png) · [SDK 图元](../../../evidence/56/56e158a92da47de493fed8dba8c6ff2be4652ec2f7a57e4d796e2c3461fdce01.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| RiskAssessmentWebDialog | 通过 | visible-text | 组合风险测评 / 完成并返回 |  |
| XWealthUtil::CWebWidget | 网页 DOM 通过 | 接收端 DOM 与同会话原生插槽、可见正文和滚动坐标 | 投资者风险问卷 / 第一部分 | 见风险测评网页对照 |

### risk-scroll · 阅读风险测评末尾条款

[Qt 原图](../../../evidence/3f/3f063a4b29798c11b405df3aa0c1801eb8c0beb201cb35d2d8d9e9e30f5de1e3.png) · [Web Console 回放图](../../../evidence/55/55614484aa07c969a75cd5b8456cf6530c6a7a11bcddd02ee2cdaca8634a0651.png) · [SDK 图元](../../../evidence/49/49f0dbd5e0b460754b18de26ab2177feba19ab0fd2af8c3bd9355be5d0799006.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| RiskAssessmentWebDialog | 通过 | visible-text | 组合风险测评 / 完成并返回 |  |
| XWealthUtil::CWebWidget | 网页 DOM 通过 | 接收端 DOM 与同会话原生插槽、可见正文和滚动坐标 | 风险确认条款 / 请确认已阅读 | 见风险测评网页对照 |

### restored · 关闭测评并恢复行情

[Qt 原图](../../../evidence/f7/f7399bffca49f1138bc05ec82e14420b016f2b860cdf1d284dc589c2e7752709.png) · [Web Console 回放图](../../../evidence/8f/8ffb89152429788715956860799ab3e772bfd381e54bb3e125a2ebde4c7a57a7.png) · [SDK 图元](../../../evidence/e6/e610837d066a47697d15b66a2366e6b6b533584150e61aa2b9bd83ef790a4225.json)

| 控件或区域 | 结果 | 检查项 | 应见内容 | 差异 |
|---|---|---|---|---|
| CBaseChartPanel | 通过 | interior-graphic |  |  |
| CLayoutView | 通过 | visible-text | 600000 / 浦发银行 / 沪深 A 股 |  |
| CMainFrame | 通过 | visible-text | 行情 / 浦发银行 / 上证指数 |  |
| CMainFrameClient | 通过 | visible-text | 盯盘宝 / 沪深 A 股 / 浦发银行 |  |
| CStockCaptionBar | 通过 | visible-text | 600000 / 浦发银行 |  |
| CSubMenuBar | 通过 | visible-text | 行情 / 选股 / 交易日历 |  |
| ConnectionStatusWidget | 通过 | visible-text | 行情已连接 |  |
| CustomPanelTabWidget | 通过 | visible-text | 指标 / 体系 / VOL / MACD |  |
| LeftMenu | 通过 | visible-text | 盯盘宝 / 异动宝 / 市场热点 |  |
| MarketLiveChartWidget | 通过 | interior-graphic |  |  |
| QFrame | 通过 | visible-text | 600000 / 沪深 A 股 |  |
| QHeaderView | 通过 | visible-text | 代码 / 名称 / 涨幅 / 现价 / 总股本 |  |
| QLabel | 通过 | visible-text | 上证指数 3281.12 / +0.64% / 3286 亿 |  |
| QListWidget | 通过 | visible-text | 盯盘宝 / 异动宝 / 市场热点 |  |
| QMainWindow | 通过 | visible-text | 行情 / 浦发银行 / 上证指数 |  |
| QSplitter | 通过 | splitter-handle-and-adjacent-panes |  |  |
| QStackedWidget | 通过 | visible-text | 600000 / 浦发银行 / 沪深 A 股 |  |
| QStatusBar | 通过 | visible-text | 已连接 / 投资需谨慎 |  |
| QTabBar | 通过 | tab-labels-and-active-tab | 沪深 A 股 / 创业板 |  |
| QTabWidget | 通过 | visible-text | 指标 / 体系 / VOL / MACD |  |
| QTableCornerButton | 通过 | control-geometry |  |  |
| QTableView | 失败 | visible-cell-values-selection-and-colors | 600000 / 浦发银行 / +1.28% / 12.80 / 87 亿 | selected-fill-differs-r0-c0 · selected-fill-differs-r0-c1 · selected-fill-differs-r0-c2 · selected-fill-differs-r0-c3 · selected-fill-differs-r0-c4 |
| QToolBar | 通过 | visible-text | 首页 / 板块 / 个股 / 自选 |  |
| QWidget | 通过 | visible-text | 盯盘宝 / 沪深 A 股 / 浦发银行 |  |
| R01 | 通过 | tab-labels-and-active-tab | 行情 / 选股 / 交易日历 |  |
| R02 | 通过 | visible-text | 首页 / 板块 / 个股 / 自选 |  |
| R03 | 通过 | visible-text | 盯盘宝 / 异动宝 / 市场热点 |  |
| R04 | 失败 | visible-cell-values-selection-and-colors | 600000 / 浦发银行 / +1.28% / 12.80 / 87 亿 | selected-fill-differs-r0-c0 · selected-fill-differs-r0-c1 · selected-fill-differs-r0-c2 · selected-fill-differs-r0-c3 · selected-fill-differs-r0-c4 |
| R05 | 通过 | interior-graphic |  |  |
| R06 | 通过 | interior-graphic |  |  |
| R07 | 通过 | interior-graphic |  |  |
| R08 | 通过 | interior-graphic |  |  |
| R09 | 通过 | tab-labels-and-active-tab | 沪深 A 股 / 创业板 |  |
| R10 | 通过 | tab-labels-and-active-tab | 指标 / 体系 / VOL / MACD |  |
| R11 | 通过 | visible-text | 上证指数 3281.12 / +0.64% / 3286 亿 |  |
| R12 | 通过 | visible-text | 模拟行情 / 投资需谨慎 |  |
| ZhSimpleChart | 通过 | interior-graphic |  |  |
| ZhTableHeaderView | 通过 | visible-text | 代码 / 名称 / 涨幅 / 现价 / 总股本 |  |
| ZhTableView | 失败 | visible-cell-values-selection-and-colors | 600000 / 浦发银行 / +1.28% / 12.80 / 87 亿 | selected-fill-differs-r0-c0 · selected-fill-differs-r0-c1 · selected-fill-differs-r0-c2 · selected-fill-differs-r0-c3 · selected-fill-differs-r0-c4 |
