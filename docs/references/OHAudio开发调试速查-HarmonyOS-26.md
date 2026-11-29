# OHAudio 开发与调试速查（HarmonyOS 26）

> 检索日期：2026-11-29
> 版本基线：稳定开发使用 API 26.0.0；API 26.0.1 Beta1 仅用于尝鲜。
> 项目场景：48 kHz、双声道、F32LE、多轨录音、常开渲染、实时监听、每轨实时效果。
> 完整官方链接见 [OHAudio官方资料索引-HarmonyOS-26.md](OHAudio官方资料索引-HarmonyOS-26.md)。

## 1. 先记住这些平台约束

### 1.1 流与资源

- OHAudio 基础播放/录制处理 PCM 数据；封装、解码、文件格式应由应用或其他媒体 API 负责。
- 非 `released` 状态的音频流会持续占用系统音频流资源，系统对并发流数量有限制。
- 暂时不用的流应及时 `Release`；Builder 不再使用时调用 `OH_AudioStreamBuilder_Destroy`。
- 本项目“渲染流常开”只适用于实时监听确实需要的场景；退出监听或页面销毁时应释放，避免流资源泄漏。

### 1.2 实时回调

- 禁止在 `OH_AudioRenderer_OnWriteDataCallback` / `OH_AudioCapturer_OnReadDataCallback` 中执行耗时操作。
- 禁止在数据回调内调用 Start/Pause/Stop/Flush/Release 等流控制接口。
- 播放回调返回 `AUDIO_DATA_CALLBACK_RESULT_VALID` 前必须填满 `audioDataSize`；数据不足时返回 `AUDIO_DATA_CALLBACK_RESULT_INVALID`。
- 最后一帧不足缓冲长度时，应补静音填满，避免历史脏数据造成杂音。
- 音频流控制接口可能耗时，官方指出 `Stop` 单次普遍超过 50 ms，不应直接在主线程调用。

### 1.3 低时延

- 通过 `OH_AudioStreamBuilder_SetLatencyMode(builder, AUDIOSTREAM_LATENCY_MODE_FAST)` 请求 FAST 通路，但系统不保证最终一定生效。
- 以下情况会回退到 NORMAL：设备不支持、流格式不支持、FAST 资源耗尽、存在更高优先级流。
- API 20 起使用 `OH_AudioRenderer_GetFastStatus` / `OH_AudioCapturer_GetFastStatus` 查询实际状态，并监听 `OnFastStatusChange`。
- FAST 回退时缓冲区大小可能变化，录制回调必须按本次传入的缓冲区大小一次性取走数据，否则可能不连续。
- FAST 播放模式不支持调整播放速度。
- 普通音乐、视频等非时延敏感场景不建议开启 FAST。

### 1.4 声道与格式

- 声道布局与声道数不匹配会导致创建音频流失败。
- 不确定布局时可不设置，或使用 `CH_LAYOUT_UNKNOWN`。
- 本项目双声道 F32LE 每帧字节数为 `2 * 4 = 8`；48 kHz 下 10 ms 为 480 帧，即 3840 字节。
- 所有多轨缓冲、效果链、FIFO 和持久化必须使用一致的采样率、声道数、样本格式和字节序。

### 1.5 焦点与中断

- 系统会在开始播放/录制时自动申请焦点，并在 Pause/Stop/Release 等情况下释放。
- 必须处理 `OH_AudioInterrupt_Hint`：`RESUME`、`PAUSE`、`STOP`、`DUCK`、`UNDUCK`、`MUTE`、`UNMUTE`。
- `INTERRUPT_FORCE` 表示系统已执行操作，应用主要同步内部状态；`INTERRUPT_SHARE` 表示应用需要自行决定是否执行。
- `RESUME` 一定为 `SHARE`，系统不会代替应用恢复，应用需要主动 Start。
- 如果默认焦点策略不满足需求，再使用 AudioSession 自定义策略，不要靠忽略中断事件硬扛。

### 1.6 耳返

- 自定义 OHAudio 耳返 = 采集流 + 公共环形缓冲 + 渲染流 + 应用内 DSP。
- 官方“自定义耳返”当前限定有线耳机场景，公共缓冲区不宜过大，否则增加时延。
- 采集流和渲染流必须同步启动、暂停、停止，避免单向运行造成缓存增长或欠载。
- 系统 AudioLoopback 是另一条硬件返听路径，适合系统预设混响/均衡器；需要应用自定义压缩、失真、Chorus、Reverb 时，优先走 OHAudio 自定义耳返。

## 2. API 版本速查

| 能力 | 起始版本 | 调试/使用要点 |
| --- | --- | --- |
| 基础 Builder、Capturer、Renderer | 10 | 生命周期和状态转换基础 |
| 声道布局、Audio Vivid、隐私属性 | 12 | 布局与声道数必须一致 |
| 新版读写数据回调类型 | 12 | 与旧 `*_Callbacks` 结构体不同 |
| `GetAudioTimestampInfo` | 15 | 音画同步优先于旧 `GetTimestamp` |
| `AUDIOSTREAM_SAMPLE_F32LE` | 17 | 本项目使用 |
| 独立 Builder 回调 setter | 20 | `SetRendererWriteDataCallback` 等 |
| FAST 状态查询/监听 | 20 | 不能假设设置 FAST 后一定生效 |
| 内录模式与启动状态回调 | 23 | API 26.0.0 起普通应用可用 |
| `GetLatency` | 23 | 区分整体、软件、硬件时延 |
| `SetMuteHint` | 24 | 不会真正静音，应用仍需送静音数据 |
| 降噪模式 | 26.0.0 | 保真 / 强降噪 / 弱降噪 |
| 耳返效果采集 | 26.0.0 | 需硬件返听、音效和 FAST 采集流 |
| 首选设备变化监听、设备增强路由 | 26.0.0 | 设备切换场景 |
| 公共错误码服务死亡/网络/存储 | 26.0.1 | 仍在 Beta，不建议生产切换 |

## 3. 生命周期检查清单

### 3.1 创建

1. 检查麦克风权限 `ohos.permission.MICROPHONE` 是否已授权。
2. 检查 `OH_AudioStreamBuilder_Create` 返回值。
3. 检查采样率、声道数、样本格式、编码类型、Usage/SourceType。
4. 检查低时延模式和声道布局。
5. 设置读写数据、中断、错误、设备变化、FAST 状态回调。
6. 如使用旧版 `OH_AudioRenderer_Callbacks` / `OH_AudioCapturer_Callbacks`，必须 `= {0}` 或逐字段显式初始化为 `nullptr`。
7. 调用 `GenerateRenderer` / `GenerateCapturer` 后检查结果和流状态。

官方特别警告：旧版 Capturer 回调结构体未初始化时，随机字段可能被当作函数指针执行，导致野指针和进程崩溃。

### 3.2 运行

- 记录 `streamId`、`state`、`latencyMode`、`fastStatus`、采样率、声道、格式。
- 记录每次回调的 `audioDataSize`、实际写入/读取字节数、回调耗时。
- 记录 `GetUnderflowCount` / `GetOverflowCount` 的变化。
- 记录中断事件的 `forceType` 与 `hint`。
- 记录输入/输出设备变化和当前路由。
- 对 FAST 回退、权限拒绝、服务死亡做显式状态提示，不要静默失败。

### 3.3 停止与释放

- Stop/Pause/Flush/Release 放到非 UI 线程。
- 停止采集与监听渲染时保持成对关系。
- 等待回调真正退出后再释放回调依赖的缓冲区、DSP 和对象。
- 释放流后销毁 Builder。
- 清空单例中的指针，避免 NAPI 二次调用悬空地址。

## 4. 按症状排查

### 4.1 创建流失败

依次检查：

- 权限是否授予，特别是麦克风和内录授权。
- 是否达到系统音频流数量上限。
- 采样格式、采样率、声道数是否被设备支持。
- 声道布局是否与声道数匹配。
- SourceType / StreamUsage 是否与业务一致。
- 是否请求了设备不支持的 FAST 能力。
- 是否返回 `AUDIOSTREAM_ERROR_SERVICE_DIED` 或 `AUDIOCOMMON_RESULT_ERROR_SERVICE_DIED`。

### 4.2 无声或输出异常

- 播放回调是否返回 `INVALID`，或未填满缓冲却返回 `VALID`。
- 是否处于音频中断、静音打断或焦点被拒绝状态。
- 是否设置了 `OH_AudioRenderer_SetSilentModeAndMixWithOthers`。
- 输出设备是否切换到非预期设备。
- 应用音量、系统音量、路由是否正常。
- 多轨混音后是否发生截断、全零或 NaN。

### 4.3 杂音、卡顿、爆音

优先怀疑实时性问题，而不是先调 DSP 参数：

- 数据回调内是否有文件 I/O、锁竞争、内存分配、日志打印或复杂算法。
- 是否出现 underrun/overrun。
- 播放数据生产是否跟不上消费速度。
- FAST 回退后缓冲区大小是否变化，录音是否仍按旧大小读取。
- 暂停、Seek、Flush 后是否残留旧数据。
- 最后一帧是否未补静音。
- 多轨效果链总耗时是否超过回调预算。
- 监听 FIFO 是否因双时钟漂移出现周期性欠载。

官方性能指南建议：卡顿问题从消费端逐层向上分析；某一层出现静音帧，通常是前一层生产不及时。

### 4.4 录音启动即闪退

- 旧版回调结构体是否完整零初始化。
- NAPI 入参数量、类型和 `napi_value` 是否校验。
- 回调函数指针是否在对象释放后仍然被调用。
- 是否在音频线程中调用了会等待其他线程的锁。
- 是否在回调中调用了 Stop/Release，形成自等待。

本项目历史问题可交叉参考：

- [录音触发闪退-napi参数未初始化.md](../problems/已完成/录音触发闪退-napi参数未初始化.md)
- [修复napi_get_cb_info参数读取.md](../plan/已完成/修复napi_get_cb_info参数读取.md)

### 4.5 停止录音卡死或 AppFreeze

- 是否在 ArkTS 主线程直接调用耗时 Stop。
- Stop 是否等待音频回调退出，而回调又在等待持有锁的控制线程。
- 锁顺序是否一致：控制线程、回调线程、NAPI 线程是否互相等待。
- 是否在持有 `engineMutex_` 时调用系统音频控制接口。
- 是否存在 Stop 与 Release 并发调用。

本项目历史问题：

- [录音停止死锁-appfreeze.md](../problems/已完成/录音停止死锁-appfreeze.md)
- [修复录音停止死锁.md](../plan/已完成/修复录音停止死锁.md)

### 4.6 耳返延迟过大

- 采集和渲染是否都实际处于 FAST；用 `GetFastStatus` 确认。
- 公共缓冲区是否过大。
- 是否每帧复制次数过多。
- 效果链是否过重，是否在渲染回调中同步执行。
- 是否使用有线耳机；自定义 OHAudio 耳返当前按官方指南仅支持有线耳机。
- 是否因焦点或设备切换导致 FAST 被禁用。

### 4.7 设备切换后异常

- 监听 Capturer/Renderer 的设备变化回调。
- 设备切换后重新确认 FAST 状态、格式和路由。
- 官方说明设备切换期间音频时间戳的 `framePosition` 和 `timestamp` 保证不倒退，但进度可能短暂停滞。
- 对 DAW 而言，设备切换时应保持播放头连续，不要因短时间无音频推进而重置时间轴。

### 4.8 音画同步偏移

- 优先使用 `OH_AudioRenderer_GetAudioTimestampInfo`。
- `Start` 后时间戳短暂为 0 是正常现象，应等有效时间戳后再做同步。
- 时间戳稳定后，查询间隔建议不低于 200 ms，避免功耗。
- `GetFramesWritten` 在 Flush 时不会清零，不建议与旧 `GetTimestamp` 配合使用。

## 5. 错误码速查

### 5.1 `OH_AudioStream_Result`

| 错误码 | 值 | 含义 |
| --- | --- | --- |
| `AUDIOSTREAM_SUCCESS` | 0 | 成功 |
| `AUDIOSTREAM_ERROR_INVALID_PARAM` | 1 | 入参错误 |
| `AUDIOSTREAM_ERROR_ILLEGAL_STATE` | 2 | 当前状态不允许 |
| `AUDIOSTREAM_ERROR_SYSTEM` | 3 | 系统通用错误 |
| `AUDIOSTREAM_ERROR_UNSUPPORTED_FORMAT` | 4 | 不支持的音频格式 |
| `AUDIOSTREAM_ERROR_UNSUPPORTED_ABILITY` | 6800104 | 功能或配置不支持（26.0.0） |
| `AUDIOSTREAM_ERROR_SERVICE_DIED` | 6800302 | 音频服务进程异常结束（26.0.0） |

### 5.2 `OH_AudioCommon_Result`

| 错误码 | 值 | 含义 |
| --- | --- | --- |
| `AUDIOCOMMON_RESULT_SUCCESS` | 0 | 成功 |
| `AUDIOCOMMON_RESULT_ERROR_PERMISSION_DENIED` | 201 | 权限不足（26.0.0） |
| `AUDIOCOMMON_RESULT_ERROR_INVALID_PARAM` | 6800101 | 入参错误 |
| `AUDIOCOMMON_RESULT_ERROR_NO_MEMORY` | 6800102 | 内存不足 |
| `AUDIOCOMMON_RESULT_ERROR_ILLEGAL_STATE` | 6800103 | 非法状态 |
| `AUDIOCOMMON_RESULT_ERROR_UNSUPPORTED` | 6800104 | 不支持 |
| `AUDIOCOMMON_RESULT_ERROR_TIMEOUT` | 6800105 | 超时 |
| `AUDIOCOMMON_RESULT_ERROR_FRAME_LENGTH_MISMATCH` | 6800106 | 帧长度不匹配（26.0.0） |
| `AUDIOCOMMON_RESULT_ERROR_STREAM_LIMIT` | 6800201 | 达到流数量上限 |
| `AUDIOCOMMON_RESULT_ERROR_SYSTEM` | 6800301 | 系统通用错误 |
| `AUDIOCOMMON_RESULT_ERROR_SERVICE_DIED` | 6800302 | 服务死亡（26.0.1 Beta） |

## 6. 官方调试工具与方法

### 6.1 DevEco Profiler

用于查看应用内线程运行、CPU 占用、卡顿和实时回调耗时。重点观察：

- 渲染回调线程是否长时间 Runnable。
- 数据生产线程是否等待锁或 I/O。
- DSP 线程是否错过回调周期。
- Native 内存是否泄漏。

### 6.2 HiSmartPerf + `zaudio`

官方音频性能指南给出的定位方法：

1. 进入 CPU Trace。
2. 勾选 `zaudio` 数据项。
3. 复现卡顿或杂音。
4. 搜索 `OnWriteData` 找到应用向系统提交播放数据的位置。
5. 检查 Runnable 时长和 CPU Usage。
6. 若线程长期得不到调度，评估接入音频工作组。

### 6.3 项目日志建议（项目实践，不是平台 API）

建议每条音频日志至少包含：

```text
ts, streamId, streamType, state, latencyMode, fastStatus,
sampleRate, channels, sampleFormat, sourceOrUsage,
callbackFrames, callbackBytes, callbackCostUs,
underflowCount, overflowCount, inputDevice, outputDevice,
interruptForce, interruptHint
```

建议对以下事件单独打点：

- 创建/启动/暂停/停止/释放成功或失败。
- FAST → NORMAL 回退及原因。
- 音频焦点中断与恢复。
- 输入/输出设备切换。
- 监听 FIFO 欠载、溢出、丢帧。
- 每轨效果链处理耗时。

## 7. 升级到 26.0.0 的回归清单

- [ ] 更新 compile/compatible/target SDK 后重新编译 Native 与 ArkTS。
- [ ] 检查手写 API 版本比较是否适配 SemVer。
- [ ] 回归录音启动、暂停、继续、停止、释放。
- [ ] 回归 FAST 模式及其回退场景。
- [ ] 回归有线耳机耳返、设备拔插、焦点中断。
- [ ] 回归后台/前台切换和长时任务。
- [ ] 回归多轨同时录制、实时效果、监听 FIFO。
- [ ] 检查 `OH_AudioCapturer_Callbacks` / `OH_AudioRenderer_Callbacks` 是否仍被使用；若使用，确认完整初始化。
- [ ] 检查 Stop/Release 是否已移出主线程。
- [ ] 检查音频服务死亡后的恢复策略。
- [ ] 在真机验证，不能只依赖模拟器；模拟器的音频设备、FAST 和路由能力可能与真机不同。

## 8. 官方来源

- [OHAudio 播放开发指南](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/using-ohaudio-for-playback)
- [OHAudio 录制开发指南](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/using-ohaudio-for-recording)
- [低时延音频播放](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-fast-playback)
- [低时延音频录制](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-fast-recording)
- [实现自定义耳返](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-ear-monitor)
- [实现低时延耳返](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-ear-monitor-loopback)
- [音频焦点介绍](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-playback-concurrency)
- [提升音频性能体验](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-performance)
- [音画同步](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-video-synchronization)
- [OHAudio C API 总览](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-ohaudio)
