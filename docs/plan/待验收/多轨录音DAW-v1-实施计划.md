# 多轨录音 DAW v1 实施计划

> 状态：实施中
> 日期：2026-11-28
> 依据：design.md（多轨录音、实时监听、实时自定义效果、鸿蒙原生 OHAudio C/C++ API）
> 编号：PLAN-DAW-V1

## 一、需求拆解（来自 design.md）

| 编号 | 需求 | 实现要点 |
| --- | --- | --- |
| R1 | 多轨录音（默认新录音=新建音轨） | native 引擎维护 Track 数组，录音写入对应 Track 缓冲 |
| R2 | 点击音轨 + 录音 = 重录该音轨 | ArkTS 维护选中态，录音时传入 trackId；未选中传 -1 表示新轨 |
| R3 | 实时监听录音（含效果） | 录音数据经效果链后混入 renderer 输出 |
| R4 | 实时自定义效果：压缩/失真/chorus/reverb | 每轨一条效果链，参数可调，实时生效 |
| R5 | 音轨长按：改名/改颜色 | ArkTS 长按手势 + 自定义弹窗（TextInput + 色板） |
| R6 | 音轨双击：切换播放模式（播完即止 / 循环） | 双击手势；循环轨显示循环水印 |
| R7 | 下滑 Mute / 上滑 Solo | pan 手势判定方向 |
| R8 | 音轨区左右滑切换音轨组（一组 4 轨，圆角矩形） | Swiper 组件，2×2 网格 |
| R9 | 底部走带：跳到开头（左）/ 播放·录音键（中）/ 节拍器（右） | 短按播放、长按录音；播放/录音中短按暂停；再按继续 |
| R10 | 节拍器：短按开关、长按调 BPM | native 生成节拍音，BPM 弹窗 40~300 |
| R11 | 最底部播放条：滑动切换播放位置 | Slider 拖动 seek |
| R12 | 设置页：录音倒计时 0~99s（默认 3）、颜色主题、当前连接设备 | Preferences 持久化；audioRoutingManager 查询输入设备 |

## 二、总体架构

```
┌──────────────────── ArkTS UI ────────────────────┐
│ Index(主页: 音轨区/走带/播放条)  Settings(设置页) │
│ 状态: AppState(项目/音轨/走带) ← rAF 轮询 native │
└───────────────┬──────────────────────────────────┘
                │ NAPI (libdaw_engine.so)
┌───────────────▼──────────────────────────────────┐
│ DawEngine (C++)                                  │
│  ├─ Transport: playhead(帧)/状态机(停止/播放/录音/暂停)│
│  ├─ Track: float 缓冲(L/R) + 元数据 + EffectChain │
│  ├─ Effects: Compressor→Distortion→Chorus→Reverb │
│  ├─ Metronome: 由 BPM + playhead 调度 click      │
│  ├─ Capturer(OHAudio, MIC): OnReadData→写轨+监听FIFO│
│  └─ Renderer(OHAudio): OnWriteData→混音→效果→输出 │
└──────────────────────────────────────────────────┘
```

- 采样率固定 48kHz、F32、双声道（录音源为单声道时镜像到 L/R）。
- 音轨缓冲为可增长 vector<float>（L/R 分离），录音追加；重录=清空后追加。
- 播放头以帧为单位（double，含小数帧），由 renderer 回调线程推进，ArkTS 通过 NAPI 轮询（rAF）。
- 监听路径：录音帧 → 写入 Track 缓冲 → 同时推入 monitor FIFO → renderer 线程取出经当前录音轨效果链混入主输出。
- 混音规则：Solo 有激活时只输出 Solo 轨；Mute 轨静音；播放模式：播完即止（到轨尾后静音）/ 循环（取模回绕）。
- 节拍器 click 由 playhead 与 BPM 计算下一次拍点，合成 1kHz（重拍）/600Hz 短促正弦包络音。

## 三、方案对比（关键选型）

### 3.1 音频 API 选型
| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A. OHAudio Native C API（回调式） | 低延迟、C/C++ 直通 DSP、design.md 指定 | 需自写混音/效果 | ✅ 采用 |
| B. ArkTS @ohos.audio AudioCapturer/Renderer | 开发简单 | 回调跨 JS/C++ 边界，延迟与 GC 抖动不可控 | ❌ |
| C. OpenSL ES | 兼容老系统 | 鸿蒙已主推 OHAudio，新 API 能力更全 | ❌ |

### 3.2 效果链挂载位置
| 方案 | 说明 | 结论 |
| --- | --- | --- |
| A. 每轨独立效果链 | 各轨可单独开关/调参，重录不影响其它轨 | ✅ 采用（更符合 DAW 习惯） |
| B. 仅主输出总线一条链 | 实现最简，但"自定义"粒度差 | ❌ 备选降级 |

### 3.3 UI 手势实现
| 方案 | 说明 | 结论 |
| --- | --- | --- |
| A. 系统组件手势（Tap/GestureGroup：LongPress+DoubleTap? 冲突） | Tap/DoubleTap 天然互斥需自行延时判定 | ✅ 采用组合：单击立即生效；双击用 onClick 计数 250ms 窗口判定；长按/上下滑用 PanGesture + LongPressGesture |
| B. 自绘手势矩阵 | 灵活但成本高 | ❌ |

注：单击选中 与 双击切换模式 的判定：单击先执行"选中"，若 250ms 内来第二次点击则补触发"切换播放模式"。长按由 LongPressGesture 独立处理；上/下滑用垂直 PanGesture（阈值 24vp）。

### 3.4 持久化
| 方案 | 说明 | 结论 |
| --- | --- | --- |
| A. 项目保存为原生 float32 双文件 + JSON 元数据（filesDir），App 退后台/退出时自动保存，启动时加载 | 保证录音不丢，实现简单（stdio） | ✅ 采用 |
| B. WAV 导出/导入 | v1 暂不做，列入后续规划 | ⏭ |

### 3.5 签名与安装
- 无 AGC 账号登录环境 → 无法生成正式调试 profile。
- 计划：先产出 unsigned HAP；尝试用 OpenHarmony hap-sign-tool（华为云 maven 镜像获取）自签 + 模拟器安装验证；失败则记录问题文档，交付 unsigned 包。

## 四、NAPI 接口设计（模块 libdaw_engine）

| 接口 | 入参 | 说明 |
| --- | --- | --- |
| init(filesDir: string) | 应用文件目录 | 初始化引擎，尝试 loadProject |
| startRecording(trackId: number) | -1=新轨，否则重录指定轨 | 打开 capturer，开启监听 |
| stopRecording() | | 关闭 capturer，停止监听 |
| play() / pause() | | 走带控制（paused→play 自动续播） |
| stop() | | 停止并回零 |
| seek(seconds: number) | | 拖动播放条 |
| getState() | → {state, positionSec, durationSec, sampleRate} | UI 轮询 |
| getTracks() | → TrackInfo[] | id/name/color/durationSec/mute/solo/loop/selected |
| setTrackName(id, name) / setTrackColor(id, color) / setTrackMute(id, on) / setTrackSolo(id, on) / setTrackLoop(id, on) | | 音轨属性 |
| setEffect(id, type, enabled, paramsJson?) | type: 0压缩/1失真/2chorus/3reverb | 效果开关与参数 |
| setMetronome(enabled, bpm) | bpm 40~300 | 节拍器 |
| saveProject() / loadProject() | | 元数据+PCM 持久化 |

## 五、DSP 设计（48kHz）

| 效果 | 算法 | 参数 |
| --- | --- | --- |
| 压缩 | 前向 RMS 包络 + 软膝折线增益（attack 5ms / release 120ms） | threshold(-60~0dB)、ratio(1~20)、makeup |
| 失真 | tanh 软削波 + 预增益，干湿混合 | drive(0~100) |
| Chorus | 双 LFO 调制延迟线(5~25ms)，L/R 相位交错 | depth/rate/mix |
| Reverb | Schroeder：4 并联梳状 + 2 串联全通，扩散网络 + 干湿 | roomSize/damp/mix |
| 节拍器 | 拍点调度 + 1kHz/600Hz 40ms 指数衰减正弦 | bpm、重拍每 4 拍 |

## 六、工程结构（本仓库）

```
AppScope/                     应用级配置(app.json5/资源)
entry/                        唯一模块
  src/main/cpp/               native 引擎+ NAPI
  src/main/ets/               ArkTS（pages/model/utils）
  src/main/resources/         图标/颜色/字符串/权限说明
docs/                         项目文档（plan/tracking/problems/...）
build-profile.json5           hvigor 根配置
oh-package.json5 / hvigorfile.ts / hvigor/hvigor-config.json5
```

## 七、里程碑与验收

1. M1 工程骨架可编译（hvigorw assembleHap 通过）
2. M2 引擎贯通：录音→监听→多轨回放（模拟器/真机不可用则离线 DSP 单测 + 日志验证）
3. M3 UI 全交互（R5~R11）
4. M4 设置页 + 主题 + 设备显示（R12）
5. M5 签名处理、模拟器 E2E、R2 上传、文档同步、git 提交推送

## 八、风险与备注

- 模拟器系统镜像未下载（Emulator26.0 无 system-image），可能需 IDE/账号下载 → 已记录 docs/problems/待处理。
- 无 AGC 登录 → 签名走自签或交付 unsigned。
- 录音需 MICROPHONE 权限动态申请（ArkTS abilityAccessCtrl）。
- 监听回路有输出-输入声学回授风险（外放+麦克风），建议佩戴耳机使用（README 说明）。

## 九、参考链接

- OHAudio C API 文档（开发者官网）：https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/using-ohaudio
- native_audiostreambuilder.h 等头文件：本地 SDK `sdk/default/openharmony/native/sysroot/usr/include/ohaudio/`
- hvigor 命令行构建：https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/ide-hvigor-command
- ArkUI 手势/组件：https://developer.huawei.com/consumer/cn/doc/harmonyos-references/js-apis-ui
- Cloudflare R2 S3 兼容 API：https://developers.cloudflare.com/r2/api/s3/api/
