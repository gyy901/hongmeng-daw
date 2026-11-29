# 问题：停止录音时主线程死锁 appfreeze（持锁 join 音频回调线程）

- 日期：2026-11-29
- 状态：已完成（2026-11-29 修复并真机验证：停止录音不再 appfreeze，状态正常转已暂停）
- 设备：nova 12 Ultra 真机
- 记录人：AI Agent
- 关联：docs/problems/待处理/录音触发闪退-napi参数未初始化.md（该问题已修复并真机验证；本文档为验证过程中发现的第二个独立 bug）

## 问题描述

修复 argc 崩溃后真机复测：长按录音键可正常开始录音（采集器运行 13s+ 无 SIGSEGV）。但**点按停止录音时应用卡死约 6 秒后被系统杀死**（回到桌面），故障类型为 appfreeze 而非 cppcrash。

## 崩溃取证

`appfreeze-com.gyy.daw-20020309-20261129103120`，Reason: `THREAD_BLOCK_6S`。主线程（Tid=pid）冻结栈：

```
#00 pthread_join
#01 std::thread::join()
#02 CapturerInClientInner::ReleaseCallbackResources(bool)
#03 CapturerInClientInner::ReleaseAudioStream(...)
#05 AudioCapturerPrivate::ReleaseImpl()
#07 OHAudioCapturer::Release()
#08 OH_AudioCapturer_Release
#09 daw::Engine::TeardownCapturer()+64     libdaw_engine.so
#10 daw::Engine::Pause()+92                libdaw_engine.so
#15 onTransportClick  Index.ets:480        (daw.pause())
#16 anonymous         Index.ets:673        (TapGesture)
```

主线程 Current Running 事件为 MMITask（点按输入），阻塞 6s+。

## 根因分析

**锁顺序死锁**：`engineMutex_` 与音频回调线程互等。

- `Engine::Pause()`（daw_engine.cpp:288-295）：先 `std::lock_guard lk(engineMutex_)`（289），再在持锁状态调 `TeardownCapturer()`（292）→ `OH_AudioCapturer_Stop/Release`（217-218）。`OH_AudioCapturer_Release` 内部 `std::thread::join()` 等待采集回调线程退出。
- 采集回调 `OnCapturerRead`（daw_engine.cpp:565-584）在回调线程里 `std::lock_guard lk(self->engineMutex_)`（576）。
- 于是：主线程持 `engineMutex_` 等回调线程 join 返回；回调线程等 `engineMutex_`（被主线程持有）→ 互等，永不进展 → 主线程阻塞 6s → `THREAD_BLOCK_6S` → 应用被杀。

同构隐患（同一原则违反）：
- `Engine::Stop()`（297-305）、`Engine::StopRecording()`（268-276）同样持锁调 TeardownCapturer。
- `Engine::Shutdown()`（159-172）持锁调 `OH_AudioRenderer_Release`；渲染回调 `OnRenderWrite→RenderBlock`（461/469）也持 `engineMutex_` → 同样死锁。
- `OnRenderInterrupt`（595）在渲染回调线程里调 `Pause()`，亦会在音频回调线程内 join 采集线程，属同类风险。

**统一原则：任何 `OH_Audio*_Stop/Release`（会 join 回调线程）都不得在持有 `engineMutex_` 时调用。**

## 可选方案

1. **两阶段 teardown（推荐）**：持锁仅做"摘除"（`recordingTrackId_=-1` 使回调无锁早退 +  swap 出 capturer 指针），放锁后再 `Stop/Release`（join）。回调见 recId<0 在加锁前早退（570-572），故放锁后 join 可迅速完成。
2. 回调改用独立细粒度锁/无锁 append：改动大、需重审所有读录音轨缓冲的并发点（SaveProject/GetTracks），风险高。
3. 把 Release 抛到后台线程：引入异步生命周期管理，复杂且易漏 join，不采用。

## 最终决策

采用方案 1。`TeardownCapturer()` 改为自包含两阶段（内部短暂持锁摘除→锁外 stop/release）；所有调用点改为**不持 `engineMutex_`** 调用它；Shutdown 的 renderer release  likewise 移到锁外。StartRecording 失败路径因 capturer_ 为 null 无需 stop/release，仅复位 recId。详见修复方案文档。