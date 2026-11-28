# 重采 Qt Replay 隐私设置对照

每个 Qt 版本分别用 Widgets 和 Qt Quick 创建相同尺寸的合成窗口。采集程序使用 SDK 的场景采集器和自动交互监听器。图片来自同一张在内存中绘制的测试图。指针事件由本机临时 HTTP 接收器从 SDK 上传的 replay segment 中解出，按测试点击的起止时间匹配。

在含 Qt 适配器的仓库根目录执行下列步骤。Qt 和已安装 SDK 必须使用相同的 Qt 主版本、MSVC 架构及 Release 配置。每次使用一套 Qt，将该 Qt 的 bin 和 SDK 的 bin 加入 PATH，并使用相应的插件和 QML 导入目录。Windows 平台插件、软件 Qt Quick 后端及缩放比例 1 可用于稳定读取窗口图像。

```powershell
$source = 'docs/qt-replay/source/privacy'
$work = '.build/privacy-review'
# 每套 Qt 各执行一次，$kit 使用 qt5 或 qt6，$qt 和 $sdk 为对应的安装目录。
cmake -S $source -B "$work/$kit" -A x64 "-DCMAKE_PREFIX_PATH=$qt;$sdk"
cmake --build "$work/$kit" --config Release --parallel 1
node "$source/record.mjs" "$work/$kit/Release/privacy_capture.exe" "$work/raw/$kit"
foreach ($family in 'widgets','qml') {
    & "$work/$kit/Release/single_input_capture.exe" $family "$work/raw/$kit/$family"
    if ($LASTEXITCODE -ne 0) { throw "Single-input capture failed for $kit/$family" }
}
```

采集完成后，使用与主报告相同的 Web Console 转换器生成回放截图。渲染需要 Node.js 24、playwright-core 和本机 Edge。用 NODE_PATH 指向已有 playwright-core 的 node_modules 即可。

```powershell
node src/Guance.Windows.Qt/tests/render_control_coverage.mjs --runtime $webclient "$work/renderer.html"
node "$source/render.mjs" "$work/raw" "$work/renderer.html" docs/qt-replay
node "$source/review.cjs" "$work/raw/results.json"
```

单输入框场景包含两个同级普通输入框，父级允许文本。Widgets 对下方的 `QLineEdit` 调用 `setReplayTextPrivacy`，QML 在下方的 `TextField` 声明 `Replay.textPrivacy: Replay.MaskAllInputs`。采集器分别用键盘替换两个值，保存编辑前后的 Qt 原图和 SDK 快照。渲染脚本核对同一对节点的明文、星号及敏感值缺失情况。

回放截图上的粉色圆圈来自实际按下事件的坐标。静态画面覆盖文本、图片和控件子树，交互验收覆盖一次鼠标左键按下与释放。日期快照的生成步骤见报告目录的 README。
