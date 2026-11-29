# 问题：录音提交后 UI 音轨列表为空（引擎有轨，getTracks 返回空数组）

- 日期：2026-11-29
- 状态：待处理（分析完成，根因收敛到 NAPI 数组输出 marshalling；本轮只分析不改代码）
- 设备：nova 12 Ultra（ADL-AL00U 7.0.0.111）真机
- 记录人：AI Agent
- 关联：docs/problems/已完成/录音触发闪退-napi参数未初始化.md、录音停止死锁-appfreeze.md（两者已修复；本问题为独立第三问题）

## 问题描述

录音可正常开始/停止（前两个崩溃已修复），走带总时长非零（如 00:44.0），证明引擎 `tracks_` 中确有音轨数据；但 UI 四个音轨槽**始终全部显示"空音轨"**，任何已录/在录音轨都不渲染卡片。

## 已确证事实（取证）

1. **引擎侧 tracks_ 非空**：
   - 实时日志（hilog tag `DawEngine`，domain 0x3200）：`10:44:34 StartRecording: new track id=1`、`StartRecording: track=1 head=1418400` ⇒ 录音轨确实创建并 push_back（daw_engine.cpp:254）。
   - `GetTransport().durationSec = MasterDurationFrames()/kSampleRate`，而 `MasterDurationFrames` 遍历 `tracks_`（跳过在录轨）取最大 Frames。录音中 UI 显示 `00:29.8 / 00:44.0`：playhead=29.8、master=44 ⇒ 存在一条**非在录**的 44s 音轨（id=0）。故 `tracks_.size() >= 2`。
2. **UI 侧 this.tracks.length == 0**：
   - `TrackCard` 仅当 `t === null` 渲染"空音轨"（Index.ets:553）。UI 恒为 4 个空槽。
   - `buildPages()` 以 `this.tracks.length` 补 null 槽（Index.ets:383-390）。4 个 null ⇒ `count == 0` ⇒ `this.tracks` 为**空数组**（若为 undefined 则 pages=[] 渲染 0 槽，与 4 槽不符）。
   - `this.tracks` 唯一赋值点 `refreshTracks()`（Index.ets:371）= `daw.getTracks()`。
3. **刷新充分，非时机问题**：poll `setInterval 33ms`（Index.ets:342），每 8 tick（≈264ms）`refreshTracks()`（365-366）；`aboutToAppear` 亦 `refreshTracksNow()`。停止后等待数秒、切后台再回前台多次 dump，仍 4 空槽。
4. **对象输出正常、数组输出为空**：`JsGetState` 用 `napi_create_object + napi_set_named_property`，UI 的 state/position/duration 均正确显示；`JsGetTracks` 用 `napi_create_array_with_length`(napi_init.cpp:242) + `napi_set_element`(307) 返回数组，JS 侧拿到空。
5. **wrapper 无变换**：`utils/DawEngine.ets` 仅 `import daw from 'libdaw_engine.so'; export { daw };` 透传，getTracks 即原生 JsGetTracks。
6. **运行时为静态 ArkTS（panda JSValueRef ABI）**：前序崩溃栈含 `panda::JSValueRef::GetValueInt32`、`ArkNativeFunctionCallBack<true>`、`stub.an`，表明该设备走静态 ArkTS NAPI 实现，而非经典 JSNApi 实现。

## 排除项

- `tracks_` 被清空：`tracks_.clear()` 仅 Shutdown(176) 与 LoadProject(735)；二者未在复测路径触发，且 duration/StartRecording 日志同进程证明轨存在。排除。
- UI ForEach key/渲染分支问题：空槽数量由 `tracks.length` 在 ForEach 之前决定（buildPages），4 null 直接反映 length=0，非 key 复用问题。排除。
- JS 传参/argc 问题：getTracks 无入参，不受已修复的 argc bug 影响。排除。
- 刷新时机/轮询停摆：33ms 轮询持续、多次手动等待与回前台仍空。排除。

## 根因假设（按可能性排序）

- **H1（最可能）静态 ArkTS NAPI 数组输出不兼容**：在 panda JSValueRef ABI 下，`napi_create_array_with_length` + `napi_set_element` 产出的数组未能被 ArkTS 侧正确读回（length 表现为 0），而对象输出（create_object/set_named_property）正常。与"对象好、数组空"的现象完全吻合。
- **H2 同机制波及 fx.enabled 子数组**：JsGetTracks 内 `enabled` 亦用 create_array_with_length+set_element（267/271）。若 H1 成立，fx.enabled 读回也应为空/默认，可在效果编辑 UI 交叉验证。
- **H3 数组长度参数类型/语义差异**：`napi_create_array_with_length` 的 length 入参在该 ABI 下语义或截断异常，导致创建出 length=0 的数组。属 H1 的子情形。
- **H4 元素 set 失败但 length 保留**：若 length 保留而元素丢失，JS length 应 >=1 → 会渲染"字段缺失的卡片"而非 4 null；与现象不符，可能性低。

## 下一步验证计划（需改代码轮次执行，本轮不动代码）

1. 在 `JsGetTracks` 入口/出口加 ENGINE_LOG：`tracks_.size()`、`napi_create_array_with_length` 与每次 `napi_set_element` 的 napi_status、返回前用 `napi_get_array_length` 读回 arr 的 length。
2. 在 `refreshTracks()` 加 console/log：`daw.getTracks().length` 与首元素 id，确认 JS 侧读回值。
3. 对照实验：改用 `napi_create_array` + `napi_set_element`（或逐元素 push）重建返回数组，观察 length 是否恢复；以区分 H1/H3。
4. 交叉验证 fx.enabled（H2）：编辑 dialog 中效果开关读回是否为默认/空。
5. 查阅静态 ArkTS NAPI 数组 interop 官方说明/已知问题（docs/references/ 补充），确认 panda ABI 下数组返回的正确写法。

## 备注

本问题不影响录音数据本身（引擎缓冲与持久化正常），仅影响 UI 列表展示与基于列表的交互（选中/重录/手势）。修复方向集中于 JsGetTracks 的数组 marshalling，而非引擎或 UI 逻辑。