# ets/ —— ArkTS UI 层

| 目录/文件 | 说明 |
| --- | --- |
| `entryability/EntryAbility.ets` | UIAbility 入口：`daw.init(filesDir)` 初始化引擎、加载设置、退后台自动保存项目 |
| `pages/Index.ets` | 主页面：音轨区（Swiper 组切换 + 2×2 卡片）、全部音轨手势、走带按钮、播放条、倒计时遮罩、音轨编辑弹窗（名称/颜色/效果/删除音轨） |
| `pages/SettingsPage.ets` | 设置页：录音倒计时 0~99s、录音监听开关（默认关）、四套颜色主题、当前录音输入设备（audio 路由管理器查询） |
| `pages/BpmDialog.ets` | 节拍器 BPM 调整弹窗（40~300，滑条+加减按钮） |
| `model/Types.ets` | 与 native 对齐的接口、色板、时间格式化、默认效果参数 |
| `model/Settings.ets` | Preferences 持久化（countdownSec/themeIndex/bpm/monitorEnabled）+ AppStorage 分发 |
| `model/Theme.ets` | 主题定义与 `applyTheme`（写入 AppStorage，全局响应） |
| `utils/DawEngine.ets` | `libdaw_engine.so` 的导入转发 |

## 关键交互实现

- 双击判定：单击先挂起 290ms，二次点击则取消单击、触发"切换播放模式"。
- 长按与单击共存：走带/节拍器按钮用 `GestureGroup(Exclusive, LongPress, Tap)`；录音长按 550ms（`HOLD_MS`），`onTouch` 按下即显示 `bindPopup` 气泡（`继续按住 · 开始录音`）并用 `Progress(Ring)` + `UIContext.animateTo` 走满 550ms 环形进度；进入录音后 `showRecordingGuide()` 让气泡切换为 `录音中 · 点按按钮停止并保存` 展示 3 秒后自动收起（阶段常量 `GUIDE_NONE/GUIDE_HOLD/GUIDE_RECORDING`）。
- 上/下滑：垂直 PanGesture，位移 >30 触发 Mute，<-30 触发 Solo。
- 状态轮询：33ms `setInterval` 读 `daw.getState()`；音轨列表约 260ms 轮询一次（操作后立即刷新）。
