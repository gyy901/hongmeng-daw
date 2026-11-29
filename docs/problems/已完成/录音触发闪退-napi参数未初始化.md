# 问题：真机触发录音即闪退（NAPI 参数未初始化）

- 日期：2026-11-29
- 状态：已完成（2026-11-29 修复并真机验证：录音启动不再 SIGSEGV）
- 设备：nova 12 Ultra（ADL-AL00U 7.0.0.111），真机 USB 调试
- 应用：com.gyy.daw（设备上 bundle），debug 包
- 记录人：AI Agent

## 问题描述

真机上应用启动正常、音轨列表可加载，但**一触发录音就闪退**。开启倒计时录音时必现；连续复现 5 次，崩溃签名完全一致。

## 崩溃取证

通过 `hidumper -s 1201 -a '-p Faultlogger -f <name>'` 读取设备故障日志（`/data/log/faultlog/faultlogger/` 无读权限，改用 hidumper）。最新一条 `cppcrash-com.gyy.daw-20020309-20261129100748`：

```
Reason: Signal:SIGSEGV(SEGV_MAPERR)@0xffff000000000000
Fault thread:
#00 panda::JSValueRef::GetValueInt32(bool&)+0     libark_jsruntime.so
#01 napi_get_value_int32+72                        libace_napi.z.so
#02 +0x162cc                                       libdaw_engine.so  (GetInt32Arg)
#03 +0x14d44                                       libdaw_engine.so  (JsStartRecording)
#04 ArkNativeFunctionCallBack<true>                libace_napi.z.so
#07 doStartRecord   entry/src/main/ets/pages/Index.ets:463
#08 anonymous       entry/src/main/ets/pages/Index.ets:445   (setInterval 倒计时回调)
SubmitterStacktrace:
#03 Timer::SetInterval
#07 startRecordFlow entry/src/main/ets/pages/Index.ets:437
Registers: x0:ffff000000000000 ...
```

5 次崩溃（095040 / 095335 / 095405 / 095436 / 100748）签名一致，均经倒计时 `setInterval` 路径。

## 根因分析（逐层排除）

### 表层现象
故障地址 `0xffff000000000000` 是 ArkCompiler `JSTaggedValue::UNDEFINED` 的位模式。崩溃在 `napi_get_value_int32 → JSValueRef::GetValueInt32+0`（第一条指令即解引用 `this=x0=0xffff000000000000`）。即：原生层把一个 **undefined/非法值**当对象指针解引用，该运行时不做容错，直接 SIGSEGV。

### 排除「JS 传了 undefined」
- `selectedTrackId` 声明为 `@State selectedTrackId: number = -1`（Index.ets:295），初值合法。
- 唯一改写点 Index.ets:524 `this.selectedTrackId = t.id`，而 `t` 来自 `daw.getTracks()`。
- 核查原生 `JsGetTracks`（napi_init.cpp:220）：`id` 永远用 `napi_create_int32(env, m.id, &v)` 写入，**`t.id` 不可能是 undefined**。
- 同一回调内 `this.countdownRemain--`、`this.countdownTimerId` 均正常执行到 463 行，说明 `this` 有效。
- 结论：JS 侧逻辑不会产出 undefined，**问题不在 ArkTS 层**。

### 真正根源：`napi_get_cb_info` 的 argc 入参被设为 0
`GetInt32Arg`（napi_init.cpp:41-52）：

```cpp
size_t argc = 0;                 // ← 入参容量 = 0
napi_value args[8];              // 未初始化
napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
if (argc <= index) return defVal;   // argc 出参=1, index=0 → 不返回
int32_t v = defVal;
napi_get_value_int32(env, args[index], &v);  // args[0] 是未初始化栈内存！
return v;
```

SDK 头文件 `native/sysroot/usr/include/napi/native_api.h:2664-2685` 明确：

> @param argc **Size of the argv array.**
> @param argv ... If there are more arguments than the provided count, **only the requested number of arguments are copied.** If there are fewer arguments provided, the rest argv is filled with undefined.

即 `argc` 是 **in/out**：入参=argv 容量，出参=实际参数个数。入参为 0 时 **一个参数都不拷贝**，`args[]` 保持未初始化；出参 argc 被改写为实际个数（1），使 `argc <= index` 判断失效，于是把**栈垃圾** `args[0]` 喂给 `napi_get_value_int32`。

在定时器回调的栈布局下，该未初始化槽位恰好是 `0xffff000000000000`，解引用即崩溃。这解释了：
- 为何与 `selectedTrackId` 的合法值无关（参数根本没被读进来）；
- 为何路径相关/偶发（栈垃圾内容随调用上下文变化，直接录音路径可能侥幸不崩）；
- 为何倒计时路径必现（该上下文栈槽稳定为非法值）。

### 影响范围（系统性）
全部 5 个 `napi_get_cb_info` 调用点都写成 `size_t argc = 0;`：

| 位置 | 函数 | 受影响参数 |
|---|---|---|
| napi_init.cpp:26 | GetStringArg | 所有字符串入参（init 的 filesDir、setTrackName 的 name） |
| napi_init.cpp:43 | GetInt32Arg | 所有 int 入参（startRecording/setTrack*/setEffect 的 id、type） |
| napi_init.cpp:56 | GetDoubleArg | seek 的 seconds、setMetronome 的 bpm |
| napi_init.cpp:69 | GetBoolArg | mute/solo/loop/enabled 等布尔入参 |
| napi_init.cpp:316 | JsSetEffect | 可选第 4 参 args[3]（效果设置对象） |

即**所有带参数的 NAPI 函数读到的都是未初始化栈内存**。多数操作（init/getTracks/play）因栈垃圾恰好无害而「看起来正常」，`startRecording` 在定时器路径下必崩；`JsSetEffect` 读 `args[3]` 为垃圾，会导致效果设置静默失效（`napi_typeof` 非 object → ptr=nullptr）或崩溃。

## 可选方案

1. **修正 argc 入参为数组容量**（`size_t argc = 8;`）——根治，5 处统一修改。
2. 在 helper 内增加类型/状态校验（`napi_typeof` + 检查 `napi_get_value_*` 返回 `napi_ok`）——纵深防御：argc 修正后，缺参槽位会被填 undefined，而该运行时对 undefined 取 int32 仍会崩，故仍需类型守卫。
3. ArkTS 侧 `?? -1` 兜底——治标，无法覆盖原生读垃圾的本质，不单独采用。

## 最终决策

采用方案 1 + 2 组合：5 处 `argc` 改为容量 8（根治），并在 GetInt32Arg/GetDoubleArg/GetBoolArg/GetStringArg 内加类型与状态校验（防御 undefined/缺参）。详见修复方案文档。修复后真机复测倒计时录音与效果设置。