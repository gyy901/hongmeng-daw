# 音轨 Mute/Solo 互斥与选中延迟优化方案

> 状态：**待验收**（M-A + S-I + S-II 三项均已实施并真机验证通过，待开发者复验手感后归档已完成）
> 日期：2026-11-29
>
> **决策记录**（2026-11-29，用户批复"开工"，采纳推荐项）：
> 1. 互斥层级：**M-A 引擎层单点互斥** + LoadProject 归一化。
> 2. 选中方案：**S-I 先行、S-II 后续**，两轮独立提交便于回退。
> 3. 双击切循环手势保留（S-I 行为变化：双击 = 先选中 + 再切循环）。
> 4. 选中 toast 保留，仅在选择目标变化时弹。
>
> 注：本文行号以实施时工作区为准（并行会话 d85d0b4 提交后代码有偏移，已同步更新）。

## 1. 问题描述与需求拆解

| 编号 | 需求 | 现象 |
| --- | --- | --- |
| R1 | 同一音轨的 Mute 与 Solo 应互斥 | 下滑（Mute）与上滑（Solo）可先后触发，卡片同时显示 M、S 徽章 |
| R2 | 主界面单击音轨卡片选中操作"不跟手"，有明显延迟 | 点击后约 0.3s 才见选中反馈；快速连点不同卡时选中滞后跟随 |
| R3 | 选中后卡片文字观感"稍微变小"，发生在新增蓝色边框之后 | 用户怀疑这与延迟同源 |

## 2. 现状与代码定位

### 2.1 Mute/Solo 状态链路

- UI 手势：`entry/src/main/ets/pages/Index.ets:618-627` `onCardPan`——下滑 `setTrackMute(!mute)`、上滑 `setTrackSolo(!solo)`，两个状态**完全独立切换**。
- UI 渲染：`Index.ets:666-680` M、S 徽章是两个独立的 `if (t.mute)` / `if (t.solo)`，可同时渲染。
- 引擎：`entry/src/main/cpp/engine/track.h:79-80` `mute_`、`solo_` 两个独立布尔，无互斥约束；`daw_engine.cpp:456-470` `SetTrackMute/SetTrackSolo` 各写各的。
- 引擎可听性规则：`daw_engine.cpp:598-612` 混音时 **mute 优先于 solo**（`if (t->Mute()) continue;` 在 anySolo 判断之前）——即 mute+solo 同亮时该轨**无声**。
- 序列化：`daw_engine.cpp:851` 以 flag 位 `(mute?1)|(solo?2)` 保存，`:942-943` 读回同样独立还原。

### 2.2 选中链路

- 点击处理：`Index.ets:581-608` `onCardClick`——单击进入 `setTimeout(290ms)` 等待可能的双击（双击切循环），**290ms 后才执行选中**。
- 选中生效路径：`selectedTrackId` 赋值 → `buildPages()`（`Index.ets:602-604`）重建 `trackPages` 引用 → 外层 ForEach 重估 key。
- key 携带选中态：外层页 key `Index.ets:838` = `page${pi}_${内容签名}_${selectedTrackId}_${recordingTrackId}`；内层卡 key `Index.ets:815` 含 mute/solo/loop/name/color/durationSec/selected/rec 全量签名。
- 轮询：`Index.ets:395-397` 每 33ms `tick()`；`:423-425` 每 8 次（≈264ms）`getTracks()` 全量拉取 + `buildPages()` 重建引用。
- 选中反馈：`Index.ets:605` 每次单击选中弹 toast。

## 3. 根因分析

### 3.1 R1：为什么 Mute/Solo 能同亮

两端都没有互斥约束：UI 层两个手势各自 toggle 自己的布尔；引擎层 `mute_`、`solo_` 独立存储。引擎的**可听性**规则已经隐含了优先级（mute 赢，同亮时无声），但**状态显示**层允许同亮——这正是最令人困惑的组合：卡片挂着 S 徽章（用户以为在独奏）却听不到声音（被 mute 压制）。

> 语义讨论：主流 DAW 里两者并非互斥（Logic/Ableton 允许同亮；Pro Tools 提供 "mute 优先/solo 优先" 选项）。但本项目交互是手势 toggle、卡片仅一枚徽章位，且引擎已是 mute 优先——产品上把 UI 状态定义为互斥是合理且低成本的，可听性规则无需改动。

### 3.2 R2：选中延迟的根因（按贡献排序）

1. **290ms 双击判定延迟（主因，协议设计问题）**：单击选中被 `setTimeout(290ms)` 故意延后。这 290ms 与性能无关，是"单击/双击消歧"的直接代价。且快速连点多张卡时，每次点击都 `clearTimeout` 前一次并重新排队——中间的卡从未显示选中，选中总滞后最后一击 290ms，"不跟手"感被进一步放大。
2. **选中触发整页重建（次因，机制问题）**：`selectedTrackId` 被拼进外层页 key，选中路径又显式 `buildPages()` 重建引用。ArkUI ForEach 的 diff **只认 key**：key 变了 = 旧节点销毁、itemGenerator 重跑。于是选中一张卡 → **整页 Grid 连同 4 张卡片全部销毁重建**（包括未选中卡）：手势重注册、全部 Text 重新测量布局、重建瞬间闪烁。这是上一轮为修"列表冻结" bug（commit 4204516）做的权衡——因为 `TrackInfo` 是 NAPI 返回的普通 interface，V1 状态管理下 @State 数组没有逐项观测能力，只能把易变状态塞进 key 强制重建。塞 key 修好了正确性，代价是把"属性更新"退化成"整页重建"。
3. **轮询叠加（抖动项）**：每 264ms 的 `getTracks()` 全量 marshalling + key 字符串拼接 diff；选中若恰逢轮询帧，感知再抖一拍。
4. **toast（小头）**：toast 创建与动画在主线程，加重一拍。

> 排除项：NAPI `setTrackMute/setTrackSolo/getTracks` 本身经上轮修复已不慢；点击手势与 Swiper/手势组的仲裁对静止点击无显著延迟。延迟不是引擎或 NAPI 的问题，是 **UI 层协议与渲染机制**的问题。

**附带发现**：内层卡 key 含 `durationSec.toFixed(1)`（`Index.ets:763`）。录音中该值每个轮询周期都在增长 → **录音期间整页每 ~264ms 销毁重建一次**，录音时的界面卡顿与这里同源（方案 II 一并解决）。

### 3.3 R3：选中后"字变小"的机制

ArkUI 默认盒模型等价于 CSS `border-box`：设置的 width/height 包含内容、padding 和 border，**内容区实际大小 = 组件尺寸 − border − padding**（官方通用样式文档）。因此：

- 选中前 `border.width = 0`，选中后变 2（`Index.ets:698-700`）→ 卡片内容盒**四周各收缩 2px**（宽度共缩 4px、高度共缩 4px）。
- 名字行可用宽度缩 4px：名字接近满行时会触发 `maxLines(1)+Ellipsis` 省略；中部 `Blank()` 弹性空间同步收紧，上下两行内容向中间"压紧"。
- 字号（15/11fp）数值上没变，但内容盒收紧 + 2px 蓝框的视觉分隔，观感上就是"字变小/变挤"。

**用户的直觉是对的**：这正是"选中做了重布局"的侧面证据。如果选中是纯属性更新（仅改边框颜色），内容盒尺寸不变，不该伴随任何布局变化。

## 4. 改动方案

### 4.1 R1：Mute/Solo 互斥

**方案 M-A：引擎层单点互斥（推荐）**
- `Engine::SetTrackMute(id, true)` 内同时 `SetSolo(false)`；`SetTrackSolo(id, true)` 内同时 `SetMute(false)`；置 false 时不动另一个。
- `LoadProject` 读回时归一化：flag 同亮的旧项目，保留 mute、清 solo（与引擎 mute 优先的可听性规则一致）。
- UI 逻辑不动（单调用即生效，`refreshTracksNow` 读回后徽章自然互斥）。
- 改动面：`daw_engine.cpp/h` 约 15 行；需重编 C++。
- 优点：单一真相源，任何调用路径（未来脚本/导入）都不会破坏互斥；旧数据读入即归一。

**方案 M-B：UI 层互斥**
- `onCardPan` 中：下滑**开** mute 时追加 `setTrackSolo(id, false)`；上滑**开** solo 时追加 `setTrackMute(id, false)`。
- 改动面：`Index.ets` 约 4 行。
- 缺点：规则分散在 UI 层；旧项目文件读回仍可能双亮（除非另加引擎读入归一化）。

> 可听性规则（`daw_engine.cpp:517-531`）两个方案下都不需要改：UI 互斥后同亮组合从交互上消失，引擎保留 mute 优先兜底。

### 4.2 R2+R3：选中延迟与"字变小"

两个改动共用一个"零重排"前提：**卡片常驻 2px 边框，只切换颜色**——未选中 `Color.Transparent`、选中 `themePrimary`、录音中 `themeRecord`。宽度恒定 → 内容盒尺寸恒定 → 选中不再引发任何布局变化，"字变小"彻底消失。若想要更强的选中反馈，可用 `.overlay()` 外扩高亮或 shadow（不占布局空间，参考官方 FAQ 用 outline 替代 border 外画的思路）。

在此前提下，两个力度：

**方案 S-I：最小改动（立竿见影，不动状态管理）**
1. `onCardClick`：**单击立即选中**（删掉 setTimeout 包裹选中）；双击窗口（280ms 同卡二击）保留切循环。行为变化：双击 = 先选中 + 再切循环（原实现双击不选中）。
2. 边框常驻 2px 只切颜色（上文）。
3. toast 仅在选中目标变化时弹（或去掉，见决策点 4）。
- 改动面：`Index.ets` 约 30 行。
- 效果：选中延迟从 ~300ms 降到即时；文字不再重排。
- 局限：key 仍携带 selected/rec → **选中仍有整页销毁重建**（闪烁仍在），只是不再有 290ms 延迟与文字重排；录音期整页周期重建也仍在。

**方案 S-II：全量改造（V2 状态管理 + 稳定 key，推荐）**

消除"整页重建"这个结构性根因：
1. 新增 `entry/src/main/ets/model/TrackVM.ets`：`@ObservedV2 class TrackVM`，`@Trace id/name/color/mute/solo/loop/durationSec/selected/recording`，提供 `syncFrom(TrackInfo)` 就地更新字段。
2. `refreshTracks()` 改为按 id 对既有 VM 做**字段就地更新**（不换数组引用），轨增删才增删 VM/重建分页。
3. `TrackCard` 由 @Builder 改为 `@ComponentV2` 子组件（V1 页面 + V2 子组件混用，实施时按官方混用规则核对；主题色经参数传入，避免页面根组件迁移扩大改动面）。
4. 内层卡 key 回归稳定身份 `t${id}`；外层页 key 只含成员签名（id 列表），**删除 mute/solo/loop/name/color/duration/selected/rec 拼接**。
5. `selected/recording` 变为 VM 的 `@Trace` 字段：选中时只改新旧两张 VM 的字段（旧卡 `selected=false`、新卡 `selected=true`），不再 `buildPages()`。`@Trace` 直通通知对应卡片刷新，**只重绘两边界框，零节点重建**。
   - 注意：selected 必须进 VM 而不是经 @Param 传递——ForEach key 稳定后父级 @Local 变化不会重跑 itemGenerator，@Param 收不到更新；@Trace 才有绕过 build 的直通通知。这正是上一轮不得不把状态塞进 key 的原因，V2 观测是正解。
6. `buildPages()` 仅在轨数/分页结构变化时调用。
- 改动面：`Index.ets` 结构性改动约 150-200 行 + 新增 TrackVM.ets；C++ 不动。
- 额外收益：录音期 key 不再含 durationSec → **录音期间不再每 264ms 整页重建**（录音卡顿一并解决）；轮询期 key 拼接与全量 diff 消失。
- 风险：状态管理改造是上一轮"列表冻结" bug 的高危回归区，需完整回归（见 §5）。

**对比**

| 维度 | S-I 最小 | S-II 全量 |
| --- | --- | --- |
| 选中延迟 | 消除（即时） | 消除（即时） |
| "字变小" | 消除 | 消除 |
| 选中整页重建/闪烁 | 仍存在 | 消除（仅两卡片重绘） |
| 录音期周期重建 | 仍存在 | 消除 |
| 改动面/风险 | 小 | 中（状态管理回归风险） |
| 可否分步 | 可作为 S-II 的第一步 | S-I 打底后继续 |

**推荐组合与顺序**：M-A（引擎互斥）+ S-I 先落地（一轮完成，直接解决用户两个痛点）→ 独立一轮做 S-II（结构性改造 + 完整回归）。若只想动一轮，直接 M-A + S-II。

## 5. 验证计划（实施后）

1. **互斥**：下滑开 M → 上滑开 S，M 自动清；徽章永不同亮；播放中验证可听性（M 静音 / S 独奏其余轨静音）；构造含双亮 flag 的旧项目文件读入后归一化；保存→读回一致。
2. **选中**：单击立即跟手（与改前手感对比）；双击仍切循环；选中边框切换时录屏逐帧对比，文字无重排；长按编辑框、下滑/上滑手势、Swiper 翻页不受影响。
3. **S-II 回归**（上轮冻结 bug 验证点全量重跑）：录音新增轨立即显示；改名实时生效；mute/solo/loop 徽章实时；录音中列表无周期性闪动（录屏 + hilog `DawUI` 观察重建频次）；大项目加载保持 ~838ms 水平。
4. 模拟器 + 真机各跑一轮。

## 6. 风险与回退

- S-I 的双击行为变化（双击=选中+循环）若体验不佳，可改为"双击恢复原选中"或去掉双击手势（见决策点 3）。
- 边框常驻 2px 使**所有未选中卡片**内容盒比现在小 2px（与当前选中态一致），属一次性视觉基线变化，无跳变。
- S-II 若回归不理想，可整体回退到 S-I 版本（两轮独立提交，便于回退）。

## 7. 决策点（待用户拍板）

1. Mute/Solo 互斥层级：**M-A 引擎（推荐）** / M-B UI 层？
2. 选中方案：**S-I 先行、S-II 后续（推荐）** / 直接 S-II / 只做 S-I？
3. 双击切循环手势是否保留？备选：卡片上加循环 toggle 小按钮 / 长按编辑弹窗加循环项（彻底消除双击窗口与误触）。
4. 选中 toast 是否保留？（保留会有一拍主线程开销与打断感；去掉后选中反馈仅剩边框）

## 8. 参考链接

- [ArkUI 通用样式（盒模型 border-box：内容区 = 尺寸 − border − padding）](https://developer.huawei.com/consumer/cn/doc/harmonyos-references-V14/js-components-common-styles-V14)
- [官方 FAQ faqs-arkui-1335（border 内画 / outline 外画替代）](https://developer.huawei.com/consumer/cn/doc/harmonyos-faqs/faqs-arkui-1335)
- [ForEach 渲染控制（diff 只认 key 的机制）](https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/arkts-rendering-control-foreach)
- [状态管理 V2：@ObservedV2 与 @Trace](https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/arkts-new-observedv2-and-trace)
- [状态管理 V2：@ComponentV2 与 @Local](https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/arkts-new-local)

## 9. 实施记录（2026-11-29，全部完成）

| 轮次 | 内容 | 提交 | 验证 |
| --- | --- | --- | --- |
| 第一轮 M-A+S-I | 引擎互斥 + LoadProject 归一化；单击立即选中（删 290ms 定时器）；常驻 2px 边框零重排；toast 仅选择变化时弹；onCardClick 调试日志 | f2959e6 | 真机 E2E 8 项全通过 |
| 第二轮 S-II | TrackVM（@ObservedV2+@Trace）+ syncVMs 就地同步 + syncSelectionFlags 镜像 + key 回归稳定身份（`t${id}` / 成员签名）+ tick 去 buildPages | 本轮提交 | 真机回归 10 项全通过（含录音新轨/改名/删除/存载） |

要点：
- "字变小"根因（border-box 内容区挤压）与"不跟手"主因（290ms 判定延迟）均已消除；选中/属性变化不再整页重建，录音期周期重建一并消除。
- V1 `@Component` 页面 + `@ObservedV2` 类 + @Builder 读取的组合真机验证可用，未引入 @ComponentV2 子组件。
- 测试工具结论：真机双击用例用 `uinput -T`（150~230ms 间隔可控）；`uitest uiInput doubleClick` 实测间隔 307ms 超 280ms 窗口；`uitest uiInput click` 坐标须全分辨率截图裁剪校准。
- 实施报告见 `docs/tracking/音轨Mute-Solo互斥与选中即时化报告.md` 与 `docs/tracking/音轨列表V2状态管理改造报告.md`。
