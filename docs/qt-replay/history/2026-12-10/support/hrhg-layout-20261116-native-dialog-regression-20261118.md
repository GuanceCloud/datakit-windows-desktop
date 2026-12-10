# Windows 原生打印对话框回归

范围：Qt 5.15.2、Qt 6.8.3 的 `QPrintDialog` 和 `QPageSetupDialog`。独立场景已经加入 `qt_control_coverage --native-dialog`；两个版本均构建成功。它使用本机 Microsoft Print to PDF 的 NativeFormat 打印机，打开真实弹窗，不调用任何打印提交 API。完成观察后请点击“取消”。

这两种类型的可见界面由 Windows 提供。两个版本共四项在 Qt 自身界面覆盖表中均标为“— 不适用”。下表只记录原生窗口回放专项。

## 当前证据与阻碍

2026-11-17 打开的 Qt 5 QPrintDialog 随后取消关闭。请求采集所得 JSON 只有 1 个 100×30 背景框，QWidget 子控件数为 0；这不是原生弹窗的实际尺寸。该结果提示 QWidget 采集未取得弹窗内容，但在取得同状态原图和回放配对前，不改判成视觉 ❌。

2026-11-18 尝试获取窗口截图时，Computer Use 返回 `IGraphicsCaptureItemInterop.CreateForMonitor failed (0x80070057)`；重新获取窗口并激活时返回 `GetCursorPos failed: 拒绝访问 (0x80070005)`。尚未取得原图，未提交打印。恢复可交互桌面后继续取证；不要用宿主窗口截图代替原生弹窗截图。

| 版本 | 控件 | 独立场景构建 | 同状态视觉配对 | Windows 原生窗口回放结论 |
|---|---|:---:|:---:|:---:|
| Qt 5.15.2 | QPrintDialog | ✅ | [11-18 用户原图与 SDK 回放](../../../evidence/d5/d55295a8ed99d90097e53465b45af555956ff2c20a883d16598eef5eb13dae03.png) | ❌ |
| Qt 5.15.2 | QPageSetupDialog | ✅ | 尚未采集 | ⚠️ |
| Qt 6.8.3 | QPrintDialog | ✅ | 尚未采集 | ⚠️ |
| Qt 6.8.3 | QPageSetupDialog | ✅ | 尚未采集 | ⚠️ |

11-18 下午复测。原生窗口显示重定向打印机、方向、页数与操作按钮，回放仅有背景。该次配对已纳入主报告。

## 复现方法

在工作树根目录 `D:\WorkSpace\rum-desktop-windows-sdk\.worktrees\windows-qt-support` 的 PowerShell 中运行。一次只打开一个对话框，取消后再切换下一项。

```powershell
# Qt 5；Qt 6 改为 qt6-split-20261024 与 6.8.3\msvc2022_64。
$env:PATH = 'D:\Dev\Qt\5.15.2\msvc2019_64\bin;' + $env:PATH
$nativeCase = 'QPrintDialog' # 另一项为 QPageSetupDialog
$nativeOutput = '.build/native-dialog-manual/' + (Get-Date -Format yyyyMMdd-HHmmss) + '/' + $nativeCase
New-Item -ItemType Directory -Force $nativeOutput | Out-Null
Set-Content "$nativeOutput/capture.request" 'capture'
& .build/qt5-split-20261024/Release/qt_control_coverage.exe --native-dialog $nativeCase --output $nativeOutput
```

弹窗打开时，定时器消费 `capture.request` 并输出当前 SDK 场景 JSON 与 manifest。需要重新配对时，在另一个 PowerShell 中向相同输出目录重新写入 `capture.request`。采集前后保持对话框状态不变；截图须是实际原生弹窗，保存原始时间与窗口标识。取到原图后通过现有 `render_control_coverage.mjs --pair` 和预览程序生成两列证据。保留采集 JSON 原始尺寸，不把它改写为原生窗口尺寸来伪装正常布局。

取消弹窗后产生 `native-finished.json`，记录 dialogResult 与 printSubmitted=false。没有配对原图的场景仍是 ⚠️；仅空框而无打印机、范围、份数或页面设置内容的回放，按对应元素标准为 ❌。不要求字体、主题、尺寸完全相同。

本轮已采集的原始数据位于工作树 `.build/native-dialog-20261117/qt5/QPrintDialog/`，与此前有效证据分开保存，尚未合并到主报告。
