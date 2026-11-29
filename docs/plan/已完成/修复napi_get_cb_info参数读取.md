# 修复方案：napi_get_cb_info 参数读取（argc 入参错误）

- 日期：2026-11-29
- 状态：已完成（2026-11-29 实施并真机验证）
- 关联问题：docs/problems/待处理/录音触发闪退-napi参数未初始化.md
- 影响文件：entry/src/main/cpp/napi_init.cpp

## 需求拆解

1. 根治真机录音闪退：原生 NAPI 函数必须读到 JS 实际传入的参数，而非未初始化栈内存。
2. 覆盖全部受影响调用点（5 处），不止 startRecording。
3. 对 undefined/缺参/类型不符做防御，避免该 ArkTS 运行时对非法值取数直接 SIGSEGV。
4. 修复后真机复测：倒计时录音、直接录音、效果设置（setEffect 第 4 参）、seek/节拍器等带参操作。

## 根因回顾

`napi_get_cb_info` 的 `argc` 为 in/out：入参=argv 容量，出参=实际个数。代码统一写成 `size_t argc = 0;`，导致**零参数被拷贝**，`args[]` 全为栈垃圾；出参 argc 又被改写为实际个数，使 `argc <= index` 的缺参保护失效。详见问题文档与 SDK 头文件 native_api.h:2664-2685。

## 方案分析

### 方案 A：仅修正 argc 容量
将 5 处 `size_t argc = 0;` 改为 `size_t argc = 8;`（与 `napi_value args[8]` 容量一致）。
- 优点：改动最小，根治「读垃圾」。
- 缺点：argc 修正后，若 JS 少传参，napi_get_cb_info 会把剩余槽位填 **undefined**；该运行时对 undefined 调 `napi_get_value_int32` 仍崩。缺参/类型不符场景未防御。

### 方案 B：argc 修正 + 类型/状态守卫（推荐）
在 A 基础上，helper 内先 `napi_typeof` 判类型，再检查 `napi_get_value_*` 返回 `napi_ok`，不符则返回默认值。
- 优点：根治 + 纵深防御；任何非法/缺参都优雅降级为默认值，不再原生崩溃。
- 缺点：改动略多（4 个 helper），但均为局部、低风险。

### 方案 C：ArkTS 侧兜底（`?? -1`）
- 不采用：无法解决原生读未初始化内存的本质，且需逐调用点打补丁，治标不治本。

## 多方案对比

| 维度 | A 仅改 argc | B argc+守卫 | C JS 兜底 |
|---|---|---|---|
| 根治读垃圾 | ✓ | ✓ | ✗ |
| 防 undefined/缺参崩溃 | ✗ | ✓ | 部分 |
| 覆盖全部带参函数 | ✓ | ✓ | ✗ |
| 改动风险 | 低 | 低 | 中（散弹式） |
| 结论 | 不足 | **采用** | 不采用 |

## 实施步骤

1. napi_init.cpp 5 处 `size_t argc = 0;` → `size_t argc = 8;`（行 26/43/56/69/316）。
2. GetInt32Arg：取参后 `napi_typeof` 须为 `napi_number`，且 `napi_get_value_int32 == napi_ok`，否则返回 defVal。
3. GetDoubleArg：同上，类型须 `napi_number`，`napi_get_value_double == napi_ok`。
4. GetBoolArg：类型须 `napi_boolean`，`napi_get_value_bool == napi_ok`。
5. GetStringArg：类型须 `napi_string`，再取长度/内容；非字符串返回 ""。
6. JsSetEffect 第 4 参：argc 修正后 args[3] 为真实值；保留现有 `napi_typeof == napi_object` 判断（缺参时为 undefined，自然跳过）。
7. 重新编译 HAP（IDE 构建链，签名走 IDE），真机安装复测。

## 参考链接

- SDK 头文件（本机）：`/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/native/sysroot/usr/include/napi/native_api.h:2664`（napi_get_cb_info argc/argv 语义）
- Node-API 官方 napi_get_cb_info：https://nodejs.org/api/n-api.html#napi_get_cb_info （argc in/out 契约一致）
- 设备故障日志：`hidumper -s 1201 -a '-p Faultlogger -f cppcrash-com.gyy.daw-20020309-20261129100748'`