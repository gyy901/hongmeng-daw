# 问题：录音后 UI 音轨列表不更新（根因：外层 ForEach key 冻结，非 NAPI marshalling）

- 日期：2026-11-29
- 状态：已完成（2026-11-29 根因修正、修复并真机验证）
- 设备：nova 12 Ultra（ADA-AL00U 7.0.0.111）真机
- 应用：com.gyy.daw 1.0.0（debug）
- 记录人：AI Agent
- 关联：docs/problems/已完成/启动加载大项目主线程冻结-LIFECYCLE_TIMEOUT.md（本轮发现的独立问题）、修复方案 docs/plan/已完成/录音后UI音轨列表为空-核验与修复.md

## 问题描述（原始）

录音可正常开始/停止，走带总时长非零（引擎确有轨），但 UI 音轨槽全部显示"空音轨"且此后不再变化（新录音轨、改名、M/S 等均不反映）。

## 原分析结论的核验与修正（重要）

前一轮分析（git cc9de9e）把根因收敛到"静态 ArkTS NAPI 数组输出 marshalling 不兼容"（H1）。本轮用带自检日志的构建在真机实测，**该结论被证伪**：

```
DawNapi: JsGetTracks self-check: native=3 readback_len=3 (status=0) is_array=1 first_type=6 first_id=0
DawUI:   refreshTracks n=3 pages=1 ...          ← @State tracks 里也是 3 轨
```

`napi_create_array_with_length` + `napi_set_element` 返回结构体数组在静态 ArkTS（panda）运行时上完全正常；`@State`（ObservedPropertyObjectPU）包装数组也正常。原文档的推导链里，"UI 4 个空槽 ⇒ this.tracks.length == 0"这一步不成立——4 空槽只说明 **ForEach 首次创建子树时的快照**是 4 个 null，不能反推当前 `tracks.length`。

## 真正根因

`Index.ets` 外层 `ForEach(this.trackPages, ...)` 的 key 生成公式为：

```ts
(page, pi) => `page${pi}_${page.length}`
```

`buildPages()` 不足 4 槽补 null，使 `page.length` 恒等于 4、`pi` 恒为 0 → **key 恒为 `page0_4`**。ArkUI ForEach 的 diff 只认 key：key 不变 → `skip mark dirty`（真机日志连续 414 条 `AceForEach: ForEachNode skip mark dirty`）→ `itemGenerator` 不重跑 → 内层 `ForEach(page)` 持有的永远是**首次创建时的旧数组引用**。音轨区 UI 冻结在首次快照：

- 首次快照=空（如上一轮启动早期 getTracks 为空的时序）→ 永远 4 空槽；
- 首次快照=2 轨（本轮启动，项目 838ms 加载完才建 UI）→ 显示 2 卡，但录音新增第 3 轨后**永不出现**。
- 同机制波及：选中高亮、REC 标记、M/S、循环水印、改名/改色——全部不更新（数据源冻结）。

本轮复现实锤（修复前）：录音后 `DawUI n=3` 而 UI 仍 2 卡+2 空槽。

## 修复

见 docs/plan/已完成/录音后UI音轨列表为空-核验与修复.md：

1. 外层 ForEach key 改为**页面全量内容签名**（每槽 id+mute/solo/loop+name+color+durationSec，空槽为 `e`），并拼入 `selectedTrackId`/`recordingTrackId`；
2. `selectedTrackId`（单击选中延时回调）与 `recordingTrackId`（tick 检测变化）变化时调用 `buildPages()` 重建 `trackPages` 引用，驱动 ForEach 重估 key。

## 验证（真机，uitest 注入手势）

- 启动加载 2 轨 → 2 卡正常显示；
- 长按录音 → `StartRecording: new track id=2` → `DawUI n=3`、`rec=-1→2→-1` → **"音轨 3"卡片立即出现**；
- 停止录音提交 → 卡片保留、时长 00:10.1 正确、REC 标记消失；
- 编辑弹窗改名（用户手动操作）→ 卡片名字实时更新（旧代码下不更新）。

## 教训

- ArkUI `ForEach` 的 keyGenerator 必须携带**全部影响渲染的内容**，仅用长度/索引做 key 的动态列表会把 UI 冻结在首次快照；
- "UI 显示旧值"不能反推"数据源是旧值"，判别实验要把数据层与渲染层分开取证。
