# Qt Session Replay 全控件对比报告

[打开当前完整报告](index.html) · [逐控件结论](report.md) · [控件清单](inventory.csv) · [验收记录](records.csv) · [证据清单](report.json)

当前版本覆盖 Qt 5.15.2 和 Qt 6.8.3 的 Widgets 与 Qt Quick / QML。HTML 可按控件、版本和结果筛选，查看 Qt 原图、回放图与采集数据。控件目录中有状态变体和组合样例，报告按各轮注明的验收标准判定。

[打开 Privacy mask 对照组](support/privacy-mask.html)。选择 Qt 版本、框架和设置，可查看 56 组原图、回放与采集 JSON。[指定单个输入框打码](support/privacy-mask.html#singleInput) 展示两个同级普通输入框在编辑前后的差异。

## 历史版本

| 验收日期 | 本轮内容 | 报告 |
| --- | --- | --- |
| 2026-12-10 | Qt 5 和 Qt 6 的浮窗业务事件关联复测。 | [完整快照](history/2026-12-10/index.html) · [逐场景结果](support/hrhg-20261210/findings.md) |
| 2026-11-28（第二轮） | 两版 Qt 的 Widgets 与 QML 各补充编辑前后两组，只遮盖指定输入框，同级输入框保留明文。 | [完整快照](history/2026-11-28.2/index.html) · [指定单个输入框打码](history/2026-11-28.2/support/privacy-mask.html#singleInput) |
| 2026-11-28 | 两版 Qt 的 Widgets 与 QML 各采集 12 组隐私设置对照，包含原图、回放、指针事件。 | [完整快照](history/2026-11-28/index.html) · [Privacy mask 对照](history/2026-11-28/support/privacy-mask.html) |
| 2026-11-27 | 在两个 QML 入口补验本地 JPEG、远端 PNG 及远端失败场景，附 8 组原图与回放对照。 | [全控件报告](history/2026-11-27/index.html) · [直达真实照片专项](history/2026-11-27/index.html#image-photos) |
| 2026-11-20 | 真实照片专项加入前的完整快照，包含 Qt 5 TreeView 文字重影复验。两版分别记录 158 和 162 项目录通过结论。 | [全控件报告](history/2026-11-20/index.html) · [逐控件结论](history/2026-11-20/report.md) |
| 2026-11-16 | 每个版本各 89 个用例，按控件比较 Qt 原图、修复前回放和当时的回放结果。 | [Qt 5 对比](history/2026-11-16/qt5.html) · [Qt 6 对比](history/2026-11-16/qt6.html) |

## 补充下一轮验收

1. 在本目录更新当前报告。将新结论和证据链接加到 `index.html`、`report.md`、`report.json` 及相应 CSV。将本轮新增的图片、日志和采集数据放在本目录下，用相对路径引用。
2. 从仓库根目录运行归档命令，使用本轮实际验收日期。同日的第二轮可用 `YYYY-MM-DD.2`。命令以本目录的完整报告为输入，生成可独立回看的日期快照。

   ```powershell
   node docs/qt-replay/archive.mjs 2026-11-28
   ```

3. 在历史表顶部追加日期、变化和快照链接。将当前报告、本轮快照和新增证据一起提交。仓库默认忽略 `docs/`，首次跟踪文件时用 `git add -f --` 指定相应文件。

离线查看时保留整个 `docs/qt-replay/` 目录。`support/` 保存当前报告的专项说明与回放页，`evidence/` 保存按 SHA-256 复用的证据，`source/` 保留扩展验收报告的原始生成脚本、基线与照片测试输入。
