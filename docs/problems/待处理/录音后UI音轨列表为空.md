# 问题：录音提交后 UI 音轨槽仍显示"空音轨"（引擎有音频但列表为空）

- 日期：2026-11-29
- 状态：待处理（本轮崩溃修复验证过程中发现的第三个独立现象，未展开）
- 设备：nova 12 Ultra 真机
- 记录人：AI Agent

## 问题描述

修复 argc 崩溃与停止死锁后真机复测：录音可开始、可停止（状态转"已暂停"），走带总时长显示 00:44.0（多次录音累计），说明引擎 `tracks_` 中确有音频数据。但 UI 四个音轨槽**全部显示"空音轨 / 长按录音键在新轨录音"**，没有渲染任何已录音轨卡片。

## 证据与矛盾点

- `Engine::GetTransport().durationSec = MasterDurationFrames()/kSampleRate`（各轨时长最大值）→ 44s 非零 ⇒ `tracks_` 非空。
- `Engine::GetTracks()` 遍历 `tracks_` 逐轨构造 TrackMeta，逻辑上应返回非空数组。
- UI `refreshTracks()`：`this.tracks = daw.getTracks(); buildPages();`；`buildPages()` 以 `this.tracks.length` 补空位。UI 显示 4 个 null 槽 ⇒ `this.tracks.length == 0` ⇒ `daw.getTracks()` 返回空数组。
- 矛盾：引擎有轨、GetTracks 代码看似正确，但 JS 侧拿到空数组。

## 待排查方向

1. NAPI `JsGetTracks` 数组/对象 marshalling 是否在真机运行时丢元素（`napi_create_array_with_length` + `napi_set_element` 路径）。
2. ArkTS 侧 `daw.getTracks()` 返回值与 `TrackInfo[]` 的类型/代理是否导致 length 为 0。
3. `refreshTracks` 轮询（trackPollCount%8）是否在停止后仍触发；ForEach `Ids.size[1]` 与槽位渲染分支。
4. 是否存在多实例/状态复位导致 UI 与引擎不同步。

## 备注

本问题与已修复的两个崩溃（argc 未初始化、持锁 join 死锁）无关，属显示/数据 marshalling 层。需单独加日志（getTracks 长度、tracks_ size）定位后再修。