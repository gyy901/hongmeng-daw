# 修复方案：录音后 UI 音轨列表为空（原生数组 vs `@State` 包装）

- 日期：2026-11-29
- 状态：已完成（2026-11-29 实施并真机验证；最终根因与原假设不同，见「最终结果」）
- 关联问题：docs/problems/已完成/录音后UI音轨列表为空.md
- 影响文件：entry/src/main/ets/pages/Index.ets、entry/src/main/cpp/napi_init.cpp（诊断日志）、entry/src/main/cpp/engine/daw_engine.cpp、entry/src/main/cpp/engine/track.{h,cpp}（启动冻结修复）
- 记录人：AI Agent

## 需求拆解

1. 复核上一轮分析文档（根因假设 H1：静态 ArkTS NAPI 数组输出 marshalling 不兼容），确认哪些结论成立、哪些论据不足。
2. 用一次真机构建把"原生返回空数组"与"`@State` 包装时丢失"两种假设区分开。
3. 修复后：录音提交 / 启动加载项目后，音轨卡片正常渲染；选中、重录、手势、编辑弹窗不受影响。
4. 留下常驻调试日志（原生 marshalling 自检 + ArkTS 侧刷新日志），后续排障不必再靠推测。

## 核验结论（对原文档的复核）

### 成立的部分（已用独立证据复核）

| 结论 | 复核方式 | 结果 |
|---|---|---|
| 引擎 `tracks_` 非空 | 走带显示 `00:31.3 / 00:46.9`；设备上 `project.dawproj` 34.9MB | 成立 |
| `this.tracks.length === 0` | 真机 hilog：外层 `ForEach` 每 ~266ms 输出 `Ids.size[1]` 且 key 不变（`page0_4`） | 成立 |
| 刷新时机无问题 | 33ms 轮询日志持续输出；截图显示走带数值在刷新 | 成立 |
| `getState` 正常、`getTracks` 异常 | 截图：状态/位置/时长正确 | 成立 |

### 不成立 / 论据不足的部分

1. **H1 的表述"静态 ArkTS NAPI 数组输出不兼容"论据不足。** `napi_create_array_with_length` + `napi_create_object` + `napi_set_element` 返回结构体数组是 OpenHarmony Node-API 官方文档给出的标准写法（见参考链接），若该写法在 ArkTS 上天然失效，不可能是平台级缺陷。原文档把它列为"最可能"，但没有排除 UI 侧更靠后的环节。
2. **原文档漏掉了一个关键差异：两条数据路径在 UI 侧的处理方式不同。**
   - `getState()` 的返回对象在 `tick()` 里被**立即解构成原始值**再写入 `@State`（`st.state`、`st.positionSec`…），对象本身从不进入状态管理。
   - `getTracks()` 的返回数组是**唯一一条把原生容器整体交给 `@State` 的路径**（`this.tracks = daw.getTracks()`）。
   - 反汇编 `modules.abc`（`ark_disasm`）确认：`tracks`/`trackPages` 编译为 `ObservedPropertyObjectPU`，`refreshTracks` 即 `__tracks.set(daw.getTracks())`；而走带相关变量全部是 `ObservedPropertySimplePU`。
   - 现象规律"原始值型 @State 全好、数组型 @State 全坏"与这个差异**完全吻合**，与"运行时数组 marshalling 坏了"只能算不矛盾。
3. 设备型号笔记：实际为 `ADA-AL00U`（原文档写 ADL-AL00U），不影响结论。

### 修正后的假设

| 假设 | 内容 | 判别信号 |
|---|---|---|
| A | 原生返回的数组在 JS 侧读回 `length === 0`（原文档 H1/H3） | ArkTS 侧 `raw.length === 0` |
| B | 原生数组正常，但 `ObservedPropertyObjectPU.set()` 包装（ObservedArray 拷贝）后 `length` 变 0 | `raw.length === N` 而赋值后 `this.tracks.length === 0` |
| C | `this.tracks.length === N`，问题在 `buildPages`/`trackPages`/ForEach | `this.tracks.length === N` 但 `trackPages[0]` 全为 null |

### 本轮新增发现（独立阻塞问题）

第一版诊断包真机启动即 `LIFECYCLE_TIMEOUT` 冻结（`EntryAbility foreground timeout`）。主线程栈实锤：`Init → LoadProjectLocked → Track::AppendInterleaved → vector::reserve`，34.9MB 项目 ≈ 364 万帧逐帧加载把主线程卡超 10s。与"音轨列表为空"无关、此前被小项目掩盖的独立 bug。已单独落文档 `docs/problems/待处理/启动加载大项目主线程冻结-LIFECYCLE_TIMEOUT.md`，本轮一并修复（分块批量加载 + ReserveFrames + SaveProject 精确 reserve），否则无法完成真机验证。

## 判别实验（一次构建）

- **原生** `JsGetTracks`：检查并记录 `napi_create_array_with_length` / `napi_set_element` 的 `napi_status`；返回前用 `napi_get_array_length`、`napi_typeof`、`napi_get_element(0)` 读回自检。仅在音轨数量变化时打印，避免每 266ms 刷屏。
- **ArkTS** `refreshTracks`：打印 `raw.length`、赋值后 `this.tracks.length`、`this.trackPages.length` 及首页槽数。
- 复现条件：设备上已有 34.9MB 项目，应用启动 `Init → LoadProject` 即有 ≥1 轨，**启动即复现**，无需依赖手势录音。

## 方案对比

| 方案 | 描述 | 优点 | 缺点 | 适用假设 |
|---|---|---|---|---|
| 1 边界归一化（ArkTS 侧） | `getTracks()` 结果逐元素读出，重建为 ArkTS 本地数组/对象字面量后再交给 `@State` | 改动小、只在 UI 边界；同时消除 `fx.enabled` 等嵌套原生数组进入 UI 状态的隐患（原文档 H2） | 每次刷新多一次浅拷贝（音轨数极少，可忽略） | B、C |
| 2 改原生写法 | 改用 `napi_create_array` + `napi_set_element`，或返回 JSON 字符串由 ArkTS 解析 | 若确为运行时数组创建问题则治本 | 盲改；JSON 方案引入字符串编解码与类型断言，可读性差 | 仅 A |
| 3 不用 `@State` 存数组 | 改用普通字段 + 手动触发刷新 | 绕开状态管理 | 违背 ArkUI 声明式范式，改动面大 | B |

## 决策

- 先做判别实验（方案 1 的代码作为候选修复与诊断日志同批构建）：若为 B/C，采用方案 1；若为 A，再按实验数据决定方案 2 的具体写法。
- 不采用原文档"直接改原生数组写法观察"的做法：在未区分 A/B 之前改原生，等于盲试。

## 最终结果（判别实验的结论与实际修复）

判别实验结果：**A/B/C 三个假设全部不成立**。真机实测（`DawNapi`/`DawUI` 日志）：

- 原生侧 `native=N readback_len=N is_array=1` —— 数组 marshalling 正常（推翻原文档 H1）；
- `@State` 直赋与 clone 重建后 `length` 均正确 —— 状态管理包装正常（推翻假设 B）；
- `buildPages` 产出的 pages 正确 —— 推翻假设 C。

真正的根因在**渲染层**：外层 `ForEach` key `page${pi}_${page.length}` 恒为 `page0_4`（补空槽使 length 恒 4），key 不变 → ArkUI ForEach 跳过更新 → 内层拿到的永远是首次快照。修复：外层 key 改为页面全量内容签名并拼入 selected/rec；selected/rec 变化时经 `buildPages()` 重建引用。

实际落地的改动（对照原步骤）：

1. `napi_init.cpp`：`JsGetTracks` 增加 status 检查 + 返回前读回自检日志（常驻，tag `DawNapi`，数量变化时打印）。
2. `Index.ets`：`refreshTracks` 增加 `DawUI` 刷新日志（签名变化时打印）；**外层 ForEach key 全量签名化**（核心修复）；`onCardClick` 选中回调与 `tick()` 的 recordingTrackId 变化处调用 `buildPages()`。
3. `daw_engine.cpp`/`track.{h,cpp}`：修复启动冻结（`ReserveFrames` + 分块批量加载 + SaveProject 精确 reserve + 耗时日志）——见 docs/problems/已完成/启动加载大项目主线程冻结-LIFECYCLE_TIMEOUT.md。
4. 真机验证：启动 2 卡显示 ✓；录音新增第 3 轨卡片立即出现 ✓；停止后 REC 消失、时长正确 ✓；编辑改名实时生效（用户手动操作确认）✓；34.9MB 项目 832ms 加载、无冻结 ✓。
5. 遗留：点选高亮/M/S/循环水印与改名走同一 key 机制，未逐项手势回归（录音数据与走带不受本轮影响）。

## 实施步骤

1. `napi_init.cpp`：`JsGetTracks` 增加状态检查与 marshalling 自检日志（常驻，按音轨数量变化触发）。
2. `Index.ets`：`refreshTracks` 增加诊断日志（hilog，tag `DawUI`），并加入候选修复。
3. `daw_engine.cpp`/`track.{h,cpp}`：修复启动冻结——`ReserveFrames` + 分块批量加载 + SaveProject 精确 reserve + 加载/保存耗时日志。
4. `hvigor assembleHap` 构建 → `hdc install` → 后台流式 `hilog` 抓取 → 启动 → 判别假设 → 截图确认卡片渲染。
5. 根据结果收敛为最终代码，删除仅用于判别的临时分支。
6. 真机验证：卡片显示、点选、长按编辑弹窗、播放到末尾自动停止、大项目启动不再冻结。

## 参考链接

- OpenHarmony Node-API 数组开发指导（`napi_create_array_with_length` / `napi_set_element` 标准用法）：https://gitee.com/openharmony/docs/blob/master/zh-cn/application-dev/napi/use-napi-about-array.md
- Node-API 参考（含 `napi_set_element` 错误码）：https://developer.huawei.com/consumer/cn/doc/harmonyos-references/napi
- ArkUI 状态管理 `@State` 对数组的包装（ObservedArray）：https://docs.openharmony.cn/pages/v5.0/zh-cn/application-dev/ui/state-management/arkts-state-management-overview.md
- 设备取证：`hdc shell hilog -x -P <pid>`（`AceForEach` 行）、`ark_disasm ets/modules.abc`（`refreshTracks`/`tracks` 访问器）
