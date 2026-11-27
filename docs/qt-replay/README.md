# Qt Session Replay 全控件对比报告

[打开当前报告](index.html) · [逐控件结论](history/2026-11-27/report.md) · [Qt 5 / Qt 6 控件清单](history/2026-11-27/inventory.csv)

当前版本覆盖 Qt 5.15.2 和 Qt 6.8.3 的 Widgets 与 Qt Quick / QML。HTML 可按控件、版本和结果筛选，查看 Qt 原图、回放图与采集数据。控件目录中有状态变体和组合样例，报告按各轮注明的验收标准判定。

## 历史版本

| 验收日期 | 本轮内容 | 报告 |
| --- | --- | --- |
| 2026-11-27 | 在两个 QML 入口补验本地 JPEG、远端 PNG 及远端失败场景，附 8 组原图与回放对照。 | [全控件报告](history/2026-11-27/index.html) · [直达真实照片专项](history/2026-11-27/index.html#image-photos) |
| 2026-11-20 | 真实照片专项加入前的完整快照，包含 Qt 5 TreeView 文字重影复验。两版分别记录 158 和 162 项目录通过结论。 | [全控件报告](history/2026-11-20/index.html) · [逐控件结论](history/2026-11-20/report.md) |
| 2026-11-16 | 每个版本各 89 个用例，按控件比较 Qt 原图、修复前回放和当时的回放结果。 | [Qt 5 对比](history/2026-11-16/qt5.html) · [Qt 6 对比](history/2026-11-16/qt6.html) |

## 补充下一轮验收

1. 将最近一版完整报告复制到同级的 `history/draft/`。在草稿中补充本轮结论、原图、回放图和采集数据，同步更新 HTML、Markdown、JSON 及受影响的 CSV。已有证据的相对链接可以直接沿用。
2. 在仓库根目录运行下面的命令，将示例日期换成本轮实际日期。同日追加一轮可用 `YYYY-MM-DD.2`。归档会收集引用的证据并保留已有快照，相同内容可跨轮次复用。验收工具生成的 `visual-review-YYYYMMDD.html` 及同目录配套导出也可直接作为输入。

   ```powershell
   node docs/qt-replay/archive.mjs 2026-11-28 docs/qt-replay/history/draft/index.html
   ```

3. 在历史表顶部追加本轮日期、变化和链接，更新本页顶部链接及 [HTML 固定入口](index.html)。随本轮变更提交新快照与新增证据。仓库默认忽略 `docs/`，首次跟踪新文件时用 `git add -f --` 指定本轮快照和证据文件。

离线查看时保留整个 `docs/qt-replay/` 目录。各版报告使用相对链接读取 `evidence/`，文件名中的 SHA-256 可用于核对原始证据。
