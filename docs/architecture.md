# 项目架构

> 本文档与代码同步维护，代码是唯一真相源头。最后更新：2026-11-29（音轨设置卡片修改即保存生效 + 播完自动停止后再播从头，见 docs/plan/已完成/音轨设置即时保存与播完自动停止后再播从头方案.md）

## 总览

鸿蒙原生多轨录音 DAW：多轨录音、实时监听、实时效果（压缩/失真/Chorus/Reverb）、节拍器、音轨手势管理。UI 用 ArkTS（ArkUI 声明式），音频引擎用 C++ + OHAudio C API，通过 NAPI 桥接。

```
┌────────────────────── ArkTS（entry/src/main/ets） ──────────────────────┐
│ EntryAbility        引擎初始化(filesDir)、退后台自动保存                  │
│ pages/Index         主页：音轨区(2×2/组, Swiper)、走带、播放条、倒计时     │
│ pages/SettingsPage  设置：倒计时秒数/主题/当前输入设备                    │
│ pages/BpmDialog     BPM 调整弹窗                                        │
│ model/Types         引擎数据类型/色板/时间格式化                          │
│ model/Settings      Preferences 持久化(countdown/theme/bpm)              │
│ model/Theme         四套主题色，AppStorage 全局生效                       │
└───────────────▲────────────────────────────────────────────────────────┘
                │ NAPI（libdaw_engine.so，nm_modname="daw_engine"）
┌───────────────▼───────────── C++（entry/src/main/cpp） ────────────────┐
│ napi_init.cpp      19 个导出函数（init/走带/音轨属性/效果/持久化…）        │
│ engine/daw_engine  引擎单例：OHAudio 渲染+采集流、走带状态机、混音、       │
│                    节拍器调度、监听 FIFO、项目二进制持久化(.dawproj)       │
│ engine/track       音轨：L/R 浮点缓冲（时间轴对齐）、元数据、MixInto        │
│ engine/effects     效果链：压缩→失真→chorus→reverb（每轨独立一条）         │
│ engine/ring_buffer 监听路径 SPSC 环形缓冲                                 │
│ types.h            采样率 48k/双声道/F32、枚举、参数结构                  │
└──────────────────────────────────────────────────────────────────────────┘
```

## 音频引擎要点

- **渲染流常开**：`OH_AudioRenderer` 初始化后即 Start（10ms/480 帧回调）。停止/暂停时输出静音；保证录音监听低延迟。
- **走带状态机**：`Stopped → (长按录音键) Recording → (短按) Paused → (短按) Playing`；播放到主时长末自动停（播放头钉在末尾）；`Play()` 时若非录音态且播放头 ≥ 主时长 > 0 则自动回零从头播放（覆盖停止/暂停停在末尾两种情形）。
- **播放头**：`playheadFrames_` 由渲染回调独占推进（double 帧数），UI 通过 `getState()` 轮询（33ms）。
- **录音**：`OH_AudioCapturer`(MIC) 回调 → 经 `recTrack_` 缓存指针写入录音轨缓冲（从播放头起对齐追加，重录先清空，起始预留 60s 容量）+ 按监听开关推入 FIFO。录音轨不参与回放混音，避免自激。容量不足由扩容 worker 线程异步扩容（见下）。
- **监听**：默认关闭（内置麦克风+扬声器外放会回授啸叫），设置页开关（`monitorEnabled`，Preferences 持久化）实时生效；开启后渲染线程从 FIFO 取帧 → 过录音轨效果链 → 混入主输出。FIFO 欠载输出静音、满则丢旧帧（容忍采集/回放双时钟漂移，v1 已知限制）。
- **混音规则**：Solo 优先；Mute 排除；播放模式=播完即止 / 循环（帧取模）。每轨先单独经效果链再累加。
- **效果链**：压缩（RMS 包络+软膝）、失真（tanh 软削波）、Chorus（双 LFO 调制延迟）、Reverb（Schroeder 4 梳状+2 全通），顺序处理。
- **节拍器**：按播放头+ BPM 计算拍点，1000Hz（重拍）/600Hz 40ms 指数衰减正弦。
- **并发**：控制面统一 `engineMutex_`（渲染回调也持有，临界区极短）；录音轨 PCM 追加持专用 `recMutex_`（与渲染锁解耦，锁序恒为 engine→rec）；采集回调经 `recTrack_` 原子指针直取录音轨，录音活动期 `DeleteTrack`/`LoadProject` 拒绝执行；持久化置 `ioBusy_` 让渲染走静音旁路；元数据有独立 `metaMutex_`。
- **持久化**：`<filesDir>/daw_project/project.dawproj`（magic+版本+逐轨元数据+交错 PCM，小端二进制）。`Init` 自动加载，`onBackground` 自动保存。

## 目录结构

| 路径 | 说明 |
| --- | --- |
| `AppScope/` | 应用级配置与图标 |
| `entry/src/main/cpp/` | native 引擎与 NAPI（详见 cpp/README.md） |
| `entry/src/main/ets/` | ArkTS UI（详见 entry 内目录） |
| `entry/src/main/resources/` | 图标/颜色/字符串/main_pages |
| `docs/` | 计划/跟踪/问题/参考文档 |
| `tools/upload_r2.js` | R2（S3 SigV4）上传脚本，凭证走环境变量 |
| `build-profile.json5` | hvigor 工程配置（compile/compatible/target SDK: HarmonyOS 26.0.0） |
| `hvigor/`, `hvigorfile.ts`, `oh-package.json5` | hvigor 6.26 / ohpm 配置 |

## 构建注意

- **项目路径必须纯 ASCII**：hvigor 校验工程路径字符集，`F:\编程文件\鸿蒙daw` 无法直接构建。当前方案是构建副本目录 `C:\hl_daw`（robocopy 同步源码后构建，产物拷回）。 junction 会因 realpath 解析失效，必须真实拷贝。
- SDK 路径：`DEVECO_SDK_HOME=C:\Program Files\Huawei\DevEco Studio\sdk`；hvigor 用 DevEco 自带 node 运行 `tools/hvigor/bin/hvigorw.js --no-daemon assembleHap`。
- ABI：arm64-v8a + x86_64（覆盖真机与模拟器）。
- **包名必须与签名 profile 匹配**：调试 profile 绑定 `com.gyy.daw`（IDE 生成，见 ~/.ohos/config/*.p7b），AppScope/app.json5 必须一致，否则 `hdc/bm install` 报成功但包实际不存在（docs/problems/已完成/HAP安装报成功但包不存在-签名profile包名不匹配.md）。安装后以 `bm dump -n com.gyy.daw` 验证。
- C++17（`std::clamp` 等依赖）。
- hilog 宏名是 `OH_LOG_Print`（该 SDK 无 `OH_LOG_PRINT`）；NAPI 无 `NAPI_CALL`/`DECLARE_NAPI_FUNCTION` 宏（自行定义/展开）。

## 调试日志（常驻）

domain `0x3200`，过滤：`hilog -x | grep -E "DawEngine|DawNapi|DawUI"`

| Tag | 来源 | 内容 |
| --- | --- | --- |
| `DawEngine` | C++ 引擎 | StartRecording/StopRecording/Init/LoadProject（含耗时 ms）/SaveProject（含耗时 ms）/Auto stop/中断与错误/DeleteTrack/SetMonitorEnabled/AsyncGrow（扩容耗时）/perf:（录音期每 3s：lag/underrun/overflow/回调耗时/FIFO 深度） |
| `DawNapi` | napi_init.cpp | `JsGetTracks` marshalling 自检（native 数量 vs 读回 length/is_array/首元素，数量变化时打印） |
| `DawUI` | Index.ets | `refreshTracks` 列表签名（n/pages/sel/rec，变化时打印） |

录音性能自检（常驻）：录音期间每 3s 输出 `DawEngine perf:` 行（wall/head/lag/underrun/overflow/mixMax/capMax/fifo），StopRecording 输出汇总；lag 应≈0、underrun 增量应为 0。

真机 UI 自动化：`hdc shell uitest uiInput click/longClick <x> <y>`（**物理像素坐标**，可用 `uitest dumpLayout -p <file>` 拿组件 bounds）+ `snapshot_display` 截图。注意：①坐标须用**全分辨率截图裁剪校准**（缩放图估算会偏 85px 量级）；②`snapshot_display -f` 文件名**仅支持 .jpeg 后缀**（.png 报 invalid）；③双击用 `uinput -T -d x y -u x y -i 150 -d x y -u x y`（间隔可控 150~230ms）——`uitest uiInput doubleClick` 实测间隔 307ms 会超出应用的 280ms 双击窗口，并行注入会丢事件。

## 已知限制 / 后续规划

1. 监听 FIFO 双时钟漂移：长时间录音偶发丢帧毛刺（v1 接受；后续可加自适应重采样）。
2. 录音中暂停即提交录音，不支持"暂停后续录"。
3. 无音轨复制、无 WAV 导出、无音符级编辑（删除音轨已支持：长按音轨 → 音轨设置 → 删除，录音中拒绝删除）。
4. 签名：签名构建已可在 CLI 进行（IDE 重生成签名材料后 CLI SignHap 可用，见 docs/tracking/debug签名接入与类型修复报告.md）。
5. 端到端测试：模拟器镜像仍未下载；真机 E2E 走 `uitest uiInput` + `snapshot_display`（已验证录-停-列表链路）。
6. ArkTS 类型以 `entry/src/main/cpp/types/libdaw_engine/Index.d.ts` 为唯一真相源，勿在 ets 内重复声明同名接口（会触发 arkts-no-structural-typing）。
7. 音轨列表数据流（2026-11-29 定稿）：`TrackVM`（`@ObservedV2`+`@Trace`，`model/TrackVM.ets`）承载音轨 UI 状态，`syncVMs` 按 id 就地同步引擎 `TrackInfo`（对象引用稳定）；ForEach key 只含稳定身份（卡 `t${id}`、页 `page${pi}_${成员签名}`），属性/选中/录音态经 `@Trace` 直通通知对应卡片，**不拼进 key、不整页重建**。历史教训（docs/problems/已完成/录音后UI音轨列表为空.md）：V1 下普通 interface 数组无逐项观测，曾先后出现"key 恒定致 UI 冻结"与"全量签名拼 key 致整页重建"两个极端，均已被 V2 观测方案取代；新增音轨渲染字段时加到 TrackVM（@Trace）+ `syncFrom`，勿再往 key 里拼。Mute/Solo 在引擎层互斥（`SetTrackMute(true)` 联动清 Solo，反之亦然；`LoadProject` 双亮 flag 归一化保留 Mute）。选中态为三态哨兵（`Index.ets` 顶部常量）：`-1` 无选中 / `-2` 空轨位幻影选中（armed，下一轨录此处；空轨位边框点亮，建轨延迟到录音开始——引擎 `StartRecording(<0)` 统一新建，零原生改动）/ `≥0` 真实音轨 id；单击音轨选中、**再点取消**（此前无取消路径，双击切循环第一击留下的选中态会使下一次长按录音键重录并清空该轨）；双击只切循环、选中态净不变（双击分支补还原）。
8. 录音扩容：扩容 worker 线程三段式（冻结前缀→无锁大拷贝→持 recMutex_ 补尾+resize 后 swap），余量 <10s 触发每次 +60s，大拷贝不进音频回调；真机 144.8s 录音 lag 恒定 27~44ms、underrun=0。录音中退后台 SaveProject 会短暂阻塞采集（与 v1 一致）。录音活动期（含扩容在途）`DeleteTrack`/`LoadProject` 拒绝执行。
9. 大项目加载：`LoadProject` 分块批量读取（4800 帧/块）+ `ReserveFrames` 预留，34.9MB 项目 ≈838ms；`SaveProject` 按实际大小 reserve。仍为主线程同步执行（onCreate/onBackground），项目达数百 MB 后需评估异步化。
