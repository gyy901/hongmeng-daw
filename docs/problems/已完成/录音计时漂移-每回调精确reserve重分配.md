# 录音计时漂移：AppendInterleaved 每回调精确 reserve 重分配风暴

- 日期：2026-11-29
- 状态：已修复，真机验证通过（2026-11-29，nova 12 Ultra）
- 现象提供：开发者真机反馈
- 分析与修复：AI Agent

## 问题现象

录音（录制新音轨）过程中，主界面左下角录音计时（`posSec`）增速逐渐变慢，持续落后现实时间；录音越长落后越明显。用户怀疑缓冲区问题。

## 关联证据

- 上一轮报告（音轨列表冻结与启动冻结修复报告.md）已录得：录 10.1s 音轨，停止时播放头仅 8.1s（落后约 2s/10s）。
- UI 计时 = `getState().positionSec` = `playheadFrames_ / 48000`，播放头只由渲染回调推进（每块 +480 帧）。要持续落后墙钟，必然是渲染回调被系统性延迟/跳过（欠载）。

## 根因

`Track::AppendInterleaved`（track.cpp）原实现：

```cpp
left_.reserve(left_.size() + frames);   // 采集回调每 10ms 执行一次
right_.reserve(right_.size() + frames);
```

libc++ 的 `vector::reserve(n)` 按 n **精确分配**（无 push_back 式几何增长）。于是 capacity 恒等于 size，每次 10ms 采集回调都对左右两个通道触发"整段缓冲重新分配 + 全量 memmove"：

- 录音 t 秒后每回调拷贝 2×48000×t×4 字节；60s 时每秒拷贝流量 >700MB，采集回调耗时随时长线性恶化；
- 原实现该拷贝在 `engineMutex_` 临界区内（OnCapturerRead 持引擎锁追加），渲染回调同锁被长时间阻塞 → 音频服务欠载，时间轴被裁剪 → 播放头持续落后墙钟 → 计时"越来越慢"；
- 仅录音路径触发，与"录新轨时发生"吻合；拷贝量随时长线性增长，与"越来越慢"吻合。

## 修复（2026-11-29，方案 C，见 docs/plan/实施中/录音计时漂移修复-监听开关-删除音轨-实施计划.md）

1. `AppendInterleaved`：容量不足时按 60s 大块跳跃增长，重分配频率从每 10ms 降到分钟级。
2. `StartRecording`：录音起始 `ReserveFrames(head + 60s)`，起步零扩容。
3. 采集回调追加改持专用 `recMutex_`（不再持 `engineMutex_`），录音轨经 `recTrack_` 原子指针直取（免每回调查表）；扩容停顿不再阻塞渲染线程。
4. 新增锁序约定 `engineMutex_ → recMutex_`（GetTracks/SaveProject 遵守）；`DeleteTrack`/`LoadProject` 在录音活动期拒绝（防采集回调持指针期间删轨 use-after-free）。
5. 常驻性能自检：录音期间每 3s 输出 `DawEngine perf:` 行（播放头 vs 墙钟 lag、underrun/overflow 增量、回调耗时峰值、FIFO 深度），StopRecording 输出汇总，可直接真机量化验证。

## 残留与 v2 规划（首轮方案，已被异步扩容取代）

- 首轮"60s 大块增长 + recMutex_ 解耦"真机实测仍残留：扩容 memmove 在采集回调内执行，停顿随时长线性变差（60s≈124ms / 120s≈328ms / 300s≈387ms），引发采集 overflow（丢输入帧）+ 经 GetTracks(engine→rec 锁序) 连带渲染 underrun（+5/+27），lag 每分钟步进 +30~280ms。
- 已追加扩容 worker 线程三段式方案（见 docs/plan/待验收/录音计时漂移修复-监听开关-删除音轨-实施计划.md 过程决策 2/3）：
  - Phase1 持 recMutex_ 冻结前缀并保证余量 → Phase2 无锁大拷贝（worker 线程）→ Phase3 持 recMutex_ 补尾 + resize(真实帧数) 后 swap。
  - 真机复测（144.8s 录音跨两个扩容点）：lag 全程 27~44ms 恒定零累积、underrun/overflow 均为 0、capMax 峰值 2.3ms、mixMax 峰值 2.5ms。
  - 过程缺陷记录：GrowCommit 首版用 vector::swap 未收缩 size，音轨帧数虚涨几十秒全零 padding（时间轴污染）+ size==capacity 触发兜底扩容退化（underrun +57、lag +280ms）；加 resize(n) 后根除。
- 录音中退后台触发 SaveProject 会短暂阻塞采集（与 v1 行为一致，仍接受）。

## 验证方法

真机录音 ≥60s：`hilog -x | grep -E "DawEngine" | grep perf`，确认 lag≈0ms、underrun 增量 0、mixMax/capMax 无毫秒级尖峰。
