# OHAudio 官方资料索引（HarmonyOS 26 系列）

> 检索日期：2026-11-29
> 适用项目：`hongmeng-daw`（C++ / OHAudio 多轨录音、实时监听、实时效果）
> 权威来源：华为开发者联盟官方文档。本文是索引与版本摘录，不替代官方 API 页面。

## 1. 版本结论

### 1.1 当前应使用的基线

| 口径 | 版本 | 状态 | 日期 | 结论 |
| --- | --- | --- | --- | --- |
| 最新正式 Release | HarmonyOS 26.0.0 / API 26.0.0 | Release | 2026-08-29 | 稳定开发、上架和回归测试基线 |
| 最新开发者尝鲜版 | HarmonyOS 26.0.1 / API 26.0.1 Beta1 | Beta1 | 2026-11-10 | 仅用于本地开发调测，官方明确说明不能上架应用市场 |
| 当前项目配置 | `compileSdkVersion` / `compatibleSdkVersion` / `targetSdkVersion` | 26.0.0 | 当前仓库 | 与最新正式 Release 对齐 |

官方版本页说明：

- HarmonyOS 开发套件 26.0.0 于 2026-08-29 正式 Release。
- HarmonyOS 26.0.1 是 26.0.0 的增量版本，仅供对新增特性有需求的开发者尝鲜。
- 使用 Beta 版 DevEco Studio 开发的应用无法上架应用市场，仅可用于本地开发调测。
- 设备实际支持哪些 API，以设备系统 API 版本为准，不能只看编译 SDK。

官方链接：

- [26.0.0 版本概览](https://developer.huawei.com/consumer/cn/doc/harmonyos-releases/overview-2600)
- [26.0.1 Beta1 版本概览](https://developer.huawei.com/consumer/cn/doc/harmonyos-releases/overview-2601)
- [所有 HarmonyOS 开发套件版本](https://developer.huawei.com/consumer/cn/doc/atomic-releases/atomic-releasenotes)
- [HarmonyOS 7（API 26）正式发布说明](https://developer.huawei.com/consumer/cn/information/news/f10fb2357bb74681929be7fb66dfd95e)

### 1.2 版本号规则变化

从 API 26.0.0 开始，API 版本号采用 SemVer：`X.Y.Z`。

| 字段 | 含义 | 适配建议 |
| --- | --- | --- |
| `X` 主版本 | 大量新功能及重要变更，可能修改 API | 必须评估并适配 |
| `Y` 次版本 | 新功能，原则上向后兼容；安全或关键体验问题可能引入不兼容 | 阅读版本说明后升级 |
| `Z` 修订版 | 问题修复和小改进，保持向后兼容 | 常规回归测试 |

26.0.0 之前使用 `X.Y.Z(N)` 格式。升级到 26 后，需要检查代码中所有手写 API 版本比较、字符串前缀判断和整数解析逻辑。

- [版本号格式调整说明](https://developer.huawei.com/consumer/cn/doc/harmonyos-releases/version-number-26)
- [应用兼容性说明](https://developer.huawei.com/consumer/cn/doc/harmonyos-releases/app-compatibility)
- [26.0.0 OS 平台行为变更总览](https://developer.huawei.com/consumer/cn/doc/harmonyos-releases/changelogs-overview-2600)

## 2. OHAudio 模块总入口

OHAudio 是系统从 API 10 引入的 Native C API，支持普通音频通路和低时延通路。当前官方模块页列出的设备范围为 Phone、PC/2in1、Tablet、TV、Wearable。

- 系统能力：`SystemCapability.Multimedia.Audio.Core`
- 动态库：`libohaudio.so`
- 起始版本：API 10
- 数据格式：基础播放/录制以 PCM 为核心；Audio Vivid 等扩展编码按专门接口使用

官方入口：

- [OHAudio 模块总览与文件汇总](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-ohaudio)
- [OHAudio 播放开发指南](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/using-ohaudio-for-playback)
- [OHAudio 录制开发指南](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/using-ohaudio-for-recording)

## 3. 头文件地图

| 头文件 | 主要用途 | 项目优先级 |
| --- | --- | --- |
| [`native_audiostreambuilder.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audiostreambuilder-h) | 创建/销毁构造器，设置采样率、声道、格式、场景、时延模式、回调、内录模式等 | 最高 |
| [`native_audiorenderer.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audiorenderer-h) | 播放流 Start/Pause/Stop/Flush/Release、音量、时间戳、欠载、低时延状态 | 最高 |
| [`native_audiocapturer.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audiocapturer-h) | 采集流 Start/Pause/Stop/Flush/Release、溢出、低时延状态、降噪 | 最高 |
| [`native_audiostream_base.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audiostream-base-h) | 流类型、采样格式、Usage/SourceType、状态、中断、时延、错误码、回调类型 | 最高 |
| [`native_audio_common.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audio-common-h) | 公共错误码、音频场景、铃声模式、降噪模式 | 高 |
| [`native_audio_session_manager.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audio-session-manager-h) | 音频会话、焦点策略、设备选择、静音提示 | 高 |
| [`native_audio_routing_manager.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audio-routing-manager-h) | 可用设备、首选设备、设备变化和麦克风遮挡检测 | 高 |
| [`native_audio_stream_manager.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audio-stream-manager-h) | 查询低时延、多声道、直通、Offload、AEC 等系统能力 | 高 |
| [`native_audio_manager.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audio-manager-h) | 获取音频管理器、音频场景及场景变化 | 中 |
| [`native_audio_resource_manager.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audio-resource-manager-h) | 音频资源管理 | 中 |
| [`native_audio_volume_manager.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audio-volume-manager-h) | 系统音量管理 | 中 |
| [`native_audio_device_base.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audio-device-base-h) | 音频设备参数类型与查询 | 中 |
| [`native_audio_device_enhance_manager.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audio-device-enhance-manager-h) | 26.0.0 新增音频设备增强路由能力 | 按需 |
| [`native_audio_accessory_common.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audio-accessory-common-h) | 外部音频配件公共结构 | 按需 |
| [`native_audio_accessory_manager.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audio-accessory-manager-h) | 外部音频配件管理 | 按需 |
| [`native_audio_accessory_input_stream_manager.h`](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/capi-native-audio-accessory-input-stream-manager-h) | 外部音频配件输入流 | 按需 |

## 4. 核心开发指南

### 4.1 播放与录制

| 指南 | 覆盖内容 |
| --- | --- |
| [推荐使用 OHAudio 开发音频播放功能（C/C++）](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/using-ohaudio-for-playback) | Builder 模式、PCM 播放、数据回调、音量、低时延、声道布局、Audio Vivid、资源释放 |
| [推荐使用 OHAudio 开发音频录制功能（C/C++）](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/using-ohaudio-for-recording) | Builder 模式、PCM 录制、数据回调、低时延、耳返效果采集、静音打断、AEC、资源释放 |
| [音频播放开发概述](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-playback-overview) | OHAudio、AudioRenderer、AVPlayer 的选型 |
| [音频录制开发概述](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-recording-overview) | OHAudio、AudioCapturer、AVRecorder 的选型，麦克风权限 |
| [选择合适的播放流类型](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/using-right-streamusage-for-playback) | StreamUsage 对音量、焦点、设备路由和播放通路的影响 |

### 4.2 低时延与实时监听

| 指南 | 覆盖内容 |
| --- | --- |
| [低时延音频播放（C/C++）](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-fast-playback) | FAST 模式、回退条件、FastStatus、回调线程限制、不支持变速 |
| [低时延音频录制（C/C++）](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-fast-recording) | FAST 模式、回退条件、FastStatus、缓冲区变化、回调线程限制 |
| [实现自定义耳返](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-ear-monitor) | 用 OHAudio 采集 + 公共缓冲区 + 播放实现应用内自定义效果耳返 |
| [实现低时延耳返](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-ear-monitor-loopback) | 系统 AudioLoopback 硬件返听、设备组合查询、混响与均衡器预设 |
| [提升音频性能体验](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-performance) | underrun/overrun、卡顿、杂音、高时延、Profiler/HiSmartPerf/zaudio 定位 |

选型提示：

- 需要在应用内做自己的压缩、失真、Chorus、Reverb：优先参考“自定义耳返”，由应用同时控制采集流和渲染流。
- 只想要系统低时延硬件返听和系统预设音效：参考 AudioLoopback；它主要是 ArkTS 接口，不应与 OHAudio C API 混为一谈。
- 普通音乐/视频播放不要为了“低延迟”盲目开启 FAST；官方只建议游戏、K 歌、直播、乐器等时延敏感场景使用。

### 4.3 焦点、会话与设备

| 指南 | 覆盖内容 |
| --- | --- |
| [音频焦点介绍](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-playback-concurrency) | 自动申请/释放焦点、InterruptForceType、InterruptHint、SHARE/FORCE、恢复播放 |
| [音频会话管理](https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/audio-session-management) | 自定义焦点策略、延迟释放焦点、会话级设备与静音行为 |
| [录制系统音频概述与接口选择](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-recording-system-audio-overview) | API 26.0.0 起普通应用可通过 OHAudio/AudioCapturer 内录 |
| [实现录制系统音频](https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/implement-system-audio-recording) | 内录启动、授权、播放端隐私策略 |
| [音画同步](https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/audio-video-synchronization) | 渲染时间戳、framePosition、启动阶段和设备切换时的同步策略 |

### 4.4 26.0.0 音频相关新增能力

官方 26.0.0 Release 与 Beta2 说明中，与本项目相关的音频能力包括：

- 录音流降噪模式设置/获取：`OH_AudioCapturer_SetNoiseReductionMode`、`OH_AudioCapturer_GetNoiseReductionMode`、`OH_AudioCapturer_GetSupportedNoiseReductionModes`（API 26.0.0）。
- 采集经过硬件耳返音效处理后的数据：`OH_AudioStreamBuilder_SetCapturerLoopbackEffectEnabled`（API 26.0.0）。
- 普通应用内录：`OH_AudioStreamBuilder_SetPlaybackCaptureMode` 从 API 23 仅限特定系统应用，API 26.0.0 起支持任意应用。
- 音频设备增强管理器：`native_audio_device_enhance_manager.h`（API 26.0.0）。
- 首选输入/输出设备变化监听：`OH_AudioRoutingManager_RegisterPreferredOutputDevicesChangeCallback` 等（API 26.0.0）。
- 系统能力查询：`OH_AudioStreamManager_IsMultichannelPlaybackSupported`、`OH_AudioStreamManager_IsDirectPlaybackSupported`、`OH_AudioStreamManager_IsOffloadPlaybackSupported`（API 26.0.0）。
- 播放渲染扩展采样率：官方播放指南说明，从 API 26.0.0 起支持 8000–384000 Hz、步长 10 Hz 的扩展采样率值，具体设备支持范围仍有差异。

来源：

- [26.0.0 OS 新增和增强特性](https://developer.huawei.com/consumer/cn/doc/harmonyos-releases/os-new-feature-2600)
- [26.0.0 Audio Kit API 变更清单](https://developer.huawei.com/consumer/cn/doc/harmonyos-releases/js-apidiff-audiokit-7003)
- [26.0.0 Beta2 Audio Kit API 变更清单](https://developer.huawei.com/consumer/cn/doc/harmonyos-releases/js-apidiff-audiokit-7002)

## 5. API 起始版本速查

以下版本号直接来自当前官方 C API 页面。

| API/能力 | 起始版本 | 说明 |
| --- | --- | --- |
| OHAudio 基础采集、渲染、Builder | 10 | 基础 PCM 流 |
| 声道布局、Audio Vivid、隐私属性 | 12 | `SetChannelLayout`、元数据回调等 |
| `OH_AudioRenderer_OnWriteDataCallback` / `OH_AudioCapturer_OnReadDataCallback` | 12 | 新版数据回调类型 |
| `OH_AudioRenderer_GetAudioTimestampInfo` | 15 | 比旧 `GetTimestamp` 更完备，适配倍速 |
| F32LE 采样格式 | 17 | `AUDIOSTREAM_SAMPLE_F32LE` |
| 独立 `SetRendererWriteDataCallback` / `SetCapturerReadDataCallback` 等 Builder setter | 20 | 与 API 12 起存在的新回调类型不是同一概念 |
| `GetFastStatus` / `OnFastStatusChange` | 20 | 查询并监听实际是否运行在 FAST 通路 |
| 内录模式与启动状态回调 | 23 | 普通应用开放到 26.0.0 |
| `OH_AudioRenderer_GetLatency` | 23 | 查询整体/软件/硬件时延 |
| `OH_AudioCapturer_SetMuteHint` | 24 | 流级静音提示，当前仅部分 PC/2in1 生效 |
| 降噪模式、耳返效果采集、设备增强路由 | 26.0.0 | 26.0.0 音频重点新增 |
| `AUDIOCOMMON_RESULT_ERROR_SERVICE_DIED` | 26.0.1 | 公共错误码 |
| `AUDIOCOMMON_RESULT_ERROR_NETWORK_CONDITION_NOT_MET` | 26.0.1 | 公共错误码 |
| `AUDIOCOMMON_RESULT_ERROR_STORAGE_NOT_ENOUGH` | 26.0.1 | 公共错误码 |

注意：`native_audio_common.h` 当前页面已出现 26.0.1 错误码，但 26.0.1 仍是 Beta1。生产工程不应为了这三个错误码切换到 Beta SDK。

## 6. 官方示例

华为官方指南直接链接的示例仓库：

- [OHAudio 录制和播放](https://gitcode.com/openharmony/applications_app_samples/tree/master/code/DocsSample/Media/Audio/OHAudio)
- [AudioRendererSampleC](https://gitcode.com/openharmony/applications_app_samples/tree/master/code/DocsSample/Media/Audio/AudioRendererSampleC)
- [AudioCapturerSampleC](https://gitcode.com/openharmony/applications_app_samples/tree/master/code/DocsSample/Media/Audio/AudioCapturerSampleC)
- [audio-native 低时延录制与播放](https://gitcode.com/HarmonyOS_Samples/audio-native)
- [华为鸿蒙示例代码中心](https://developer.huawei.com/consumer/cn/samples/)

示例可能仍使用旧版 `OH_AudioRenderer_Callbacks` / `OH_AudioCapturer_Callbacks` 结构体。阅读时应结合当前 API 页的“不再推荐”和初始化要求，不能直接照搬。

## 7. 后续维护清单

当华为发布新的正式 Release 或 OHAudio 页面发生明显变化时：

1. 更新第 1 节“最新正式 Release / 最新 Beta”结论。
2. 核对 `build-profile.json5` 的 compile/compatible/target SDK 是否仍与文档基线一致。
3. 重新核对第 5 节新增 API 的起始版本和废弃标记。
4. 检查低时延、耳返、内录、焦点、权限相关限制是否变化。
5. 同步更新《OHAudio开发调试速查-HarmonyOS-26.md》中的排障建议。
6. 在文档中保留检索日期，避免把历史快照误认为实时页面。
