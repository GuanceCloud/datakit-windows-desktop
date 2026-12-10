# 浮窗业务事件关联验收

5 个浮窗场景的 View、Action、Log 关联已修复。Qt 5.15.2 和 Qt 6.8.3 的 21 个场景均通过关联检查，两个版本的 193 条视觉检查均有 24 条失败。

原验收程序先开启业务 View 和 Action，再打开浮动面板、显示对话框或返回主窗口。应用同时启用自动窗口 View 时，窗口切换会结束当前业务 View。手动管理业务页面的应用可设置 `enableAutomaticViews = false`。修复前后使用相同的场景、事件观察器和断言。

| 运行 | View、Action、Log 关联 | RUM / Log HTTP | Replay 接收批次 | SDK 事件 |
| --- | --- | --- | --- | --- |
| before-qt5 · Qt 5.15.2 | 16 / 21 | 200 / 200 | 16 | [完整事件](../../../evidence/be/be6ef777014bd73416d2b72696ad16cc02f98b4ee7d540aa1468d4490f6df779.json) |
| after-qt5 · Qt 5.15.2 | 21 / 21 | 200 / 200 | 12 | [完整事件](../../../evidence/ea/eaa4c5acfddfdb0ea2005780750a7b3d780c385fa314cd1339642cab57472d98.json) |
| after-qt6 · Qt 6.8.3 | 21 / 21 | 200 / 200 | 12 | [完整事件](../../../evidence/be/be098c113cbec15bd6cb07db5dfba53b81999cd8fa0a282abec395395669767c.json) |

| 场景 | Qt 5 修复前 | Qt 5 修复后 | Qt 6 修复后 |
| --- | --- | --- | --- |
| `floating` | 关联失败 | 关联通过 | 关联通过 |
| `components-redocked` | 关联失败 | 关联通过 | 关联通过 |
| `status-dialog` | 关联失败 | 关联通过 | 关联通过 |
| `risk` | 关联失败 | 关联通过 | 关联通过 |
| `risk-scroll` | 关联失败 | 关联通过 | 关联通过 |

每个场景核对实际事件的 `session_id`、`view_id`、`view_name`、`action_id`、`action_name` 和完成日志，并检查操作期间是否切换业务 View。接收器运行在本机；两次修复后运行均收到 Replay 数据。

视觉检查每版各有 166 项通过、24 项失败、1 项遮罩、2 项另验 DOM。两项网页内容另由网页检查通过。详情见[本轮计数及运行标识](../../../evidence/0c/0cc296582022e89f76cbf79deaa33bcb17f1e01c7ff155380162bb2bc1f026b9.json)。
