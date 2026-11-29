# 实施报告：音轨 Mute/Solo 互斥 + 选中即时化（方案 M-A + S-I）

- 日期：2026-11-29
- 需求：开发者反馈——①同一音轨 Mute 与 Solo 可同时点亮，应互斥；②单击音轨卡片选中明显延迟不跟手；③选中新增蓝色边框后卡片文字观感变小。按《docs/plan/实施中/音轨Mute-Solo互斥与选中延迟优化方案.md》推荐路线执行第一轮（M-A 引擎互斥 + S-I 最小改动），S-II（V2 状态管理 + 稳定 key）为独立后续一轮。
- 记录人：AI Agent
- 设备：真机 nova 12 Ultra（2UCUT24731003840）

## 实施思路

1. **互斥收敛到引擎单点**：Mute/Solo 的可听性规则本就 Mute 优先（同亮时无声），但状态层两端（UI 手势 + 引擎布尔）都无约束。在 `Engine::SetTrackMute/SetTrackSolo` 单点联动清对方，任何调用路径一致；`LoadProject` 读回双亮 flag 时归一化（保留 Mute 清 Solo，与可听性规则一致）。
2. **选中延迟主因是 290ms 双击判定定时器**：单击选中本要等 `setTimeout(290)` 才执行。改为单击立即选中，双击判定交由原有的 `lastTapTime` 280ms 窗口独立完成（双击 = 第一击已选中 + 第二击切循环）。
3. **"字变小"是 ArkUI border-box 盒模型的 border 挤占内容区**：选中时 border 宽度 0↔2 变化导致卡片内容盒四周各缩 2px 重排。改为**常驻 2px 边框只切颜色**（透明↔蓝↔红），内容盒恒定，选中零重排。

## 代码改动说明

- `entry/src/main/cpp/engine/daw_engine.cpp`
  - `SetTrackMute`：置 true 时联动 `SetSolo(false)`（关 Mute 不动 Solo）；
  - `SetTrackSolo`：置 true 时联动 `SetMute(false)`（关 Solo 不动 Mute）；
  - `LoadProject`：flag 位读回处增加双亮归一化（mute && solo → 清 solo）。
- `entry/src/main/ets/pages/Index.ets`
  - `onCardClick`：删除 `singleTapTimerId` 定时器（含字段声明），单击立即选中 + `buildPages()` + toast；toast 仅在选择目标变化时弹；双击分支保持原逻辑（切循环）；
  - `TrackCard` 边框：`width: 2` 常驻，颜色按 选中→蓝 / 录音中→红 / 其他→`Color.Transparent` 切换；
  - `onCardClick` 增加 DawUI 调试日志：单击/双击分支、点击间隔、loop 目标值（`hilog | grep onCardClick`）。

## 检验结果（真机 nova 12 Ultra，BUILD SUCCESSFUL ×2 轮）

| # | 用例 | 结果 |
| --- | --- | --- |
| 1 | 单击卡片立即出现蓝色选中边框 + toast（点击后即刻截图已呈现） | ✅ 无 290ms 延迟 |
| 2 | 选中卡与未选中卡文字同位同尺寸（对比截图，零重排，"字变小"消除） | ✅ |
| 3 | 卡片 1 下滑 → M 徽章点亮 | ✅ |
| 4 | 卡片 1 上滑 → S 点亮且 **M 自动熄灭**（互斥；旧版会 M/S 同亮） | ✅ |
| 5 | 再上滑 → S 熄灭 | ✅ |
| 6 | 双击切循环：`uinput -T` 150ms 间隔注入，日志 `doubleTap interval=220ms loop->1`，⟳ 循环水印渲染；再双击 `interval=232ms loop->0` 水印消失 | ✅ |
| 7 | 退后台 SaveProject（34.9MB）→ 重启 LoadProject 842ms → 2 轨时长完好、无 M/S/循环残留、sel=-1（用户数据还原如初） | ✅ |
| 8 | hilog 全程无异常/崩溃 | ✅ |

### 过程中的发现（已记录，供后续参考）

- `uitest uiInput doubleClick` 的两次点击实测间隔 **307ms**，超过应用 280ms 双击窗口（`onCardClick singleTap interval=307ms`），导致双击用例假失败；并行 `&` 注入则直接丢事件。改用 `uinput -T -d/-u -i 150` 显式序列（220/232ms）后验证通过。**结论：真机双击类用例用 `uinput -T`，不要用 `uitest uiInput doubleClick`**。
- S-I 后选中仍走"整页销毁重建"（key 仍携带 selected/rec，方案已知局限），本轮截图确认重建后无可见异常；S-II 将消除重建本身。

## 下一步规划

- **S-II（独立一轮，随后执行）**：引入 `@ObservedV2`+`@Trace` 的 TrackVM、key 回归稳定 `t${id}`、selected/rec 走 VM 字段直通通知——选中只重绘两边界框、消除整页重建；顺带消除录音期 `durationSec` 变化导致的每 264ms 整页重建。
- 计划文档保持 `docs/plan/实施中/`，S-II 完成并验收后移入 待验收/已完成。
