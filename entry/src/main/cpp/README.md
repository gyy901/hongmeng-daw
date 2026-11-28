# cpp/ —— native 音频引擎（libdaw_engine.so）

OHAudio C API 实现的多轨录音引擎，经 NAPI 暴露给 ArkTS（模块名 `daw_engine`，导入 `libdaw_engine.so`）。

## 文件

| 文件 | 说明 |
| --- | --- |
| `napi_init.cpp` | NAPI 桥接层：19 个导出函数（init/startRecording/play/pause/seek/getState/getTracks/setTrack*/setEffect/setMetronome/save/loadProject 等） |
| `types.h` | 常量（48kHz/立体声/F32/480 帧回调）、枚举（走带/播放模式/效果）、效果参数结构 |
| `engine/daw_engine.h/.cpp` | 引擎单例：OHAudio 渲染/采集流、走带状态机、混音、节拍器、监听 FIFO、项目二进制持久化 |
| `engine/track.h/.cpp` | 音轨：L/R 浮点缓冲（时间轴从 0 对齐）、元数据（互斥保护）、MixInto 混音 |
| `engine/effects.h/.cpp` | 每轨效果链：压缩→失真→Chorus→Reverb |
| `engine/ring_buffer.h` | 监听路径 SPSC 无锁环形缓冲（2 的幂容量） |
| `types/libdaw_engine/` | ArkTS 类型声明 + oh-package（NAPI 标准挂接方式） |

## 线程与锁

- 渲染回调线程：混音 + 效果 + 节拍器 + 推进播放头（持 `engineMutex_`，临界区短）。
- 采集回调线程：写录音轨缓冲 + 监听 FIFO（录音轨不参与回放混音，无并发读）。
- NAPI/UI 线程：控制操作统一走 `engineMutex_`；持久化置 `ioBusy_` 后渲染走静音旁路。
- 元数据（名称/颜色/mute/solo/模式）独立 `metaMutex_`，读写各自加锁。

## SDK 适配记录（踩坑）

- hilog 宏为 `OH_LOG_Print`（本 SDK 无 `OH_LOG_PRINT`）。
- `NAPI_CALL` / `DECLARE_NAPI_FUNCTION` 未随 SDK 头文件提供，本目录自行定义。
- `std::string::data()` 在该 sysroot 返回 const，写回字符串要用 `&out[0]`。
- 需要 C++17（`std::clamp`）。

## 构建

由 hvigor 的 `externalNativeOptions`（见 `entry/build-profile.json5`）驱动 CMake+Ninja，ABI：arm64-v8a、x86_64。
