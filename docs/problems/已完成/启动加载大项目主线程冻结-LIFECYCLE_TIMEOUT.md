# 问题：启动加载大项目主线程冻结（LIFECYCLE_TIMEOUT）

- 日期：2026-11-29
- 状态：已完成（2026-11-29 修复并真机验证：34.9MB 项目加载 838ms，启动正常）
- 设备：nova 12 Ultra（ADA-AL00U 7.0.0.111）真机
- 应用：com.gyy.daw 1.0.0（debug）
- 记录人：AI Agent
- 关联：docs/plan/已完成/录音后UI音轨列表为空-核验与修复.md（本轮验证时发现的独立阻塞问题）

## 问题描述

项目文件增长到 34.9MB 后（两轨约 91s 音频），冷启动必现启动冻结：进程存活约 10s 被系统按 `LIFECYCLE_TIMEOUT` 终止，无法进入界面。项目较小时可正常启动，故此前未暴露。

## 取证（faultlog sysfreeze-com.gyy.daw-20020309-20261129110334224.log）

- `Reason:LIFECYCLE_TIMEOUT`，`ability:EntryAbility foreground timeout`，主线程 blocked ≥2500ms。
- 进程 I/O：`rchar 35637882`（≈35.6MB，即项目文件）。
- 主线程栈（连续采样一致）：

```
#06 std::vector<float>::reserve(unsigned long)        ← 17MB 级重分配拷贝
#07 daw::Track::AppendInterleaved(float const*, long)
#08 daw::Engine::LoadProjectLocked()
#09 daw::Engine::Init(std::string)
#10 JsInit → EntryAbility.onCreate（主线程）
```

## 根因

`Engine::Init` 在主线程 `onCreate` 内同步调 `LoadProjectLocked`，加载循环为逐帧模式：34.9MB ≈ 364 万帧 → 364 万次 `AppendInterleaved`（每次 2×reserve + 2×push_back），且向量增长期反复 reserve 重分配（单次最大拷贝 ~17MB），主线程累计卡超 10s。

同构风险点：`SaveProject` 的逐帧 `AppendF32`（~730 万次 push_back）在 `onBackground` 主线程执行（当前 34.9MB 约数百 ms，未触发冻结；项目增大数倍后会）。

## 修复（2026-11-29）

- `Track` 新增 `ReserveFrames(int64_t)`：加载前一次性预留容量，消除重分配拷贝；
- `LoadProjectLocked`：逐帧改分块（4800 帧/块，100ms@48k）批量 `AppendInterleaved`，调用次数 364 万 → 数百；
- `SaveProject`：按实际字节数 `out.reserve`（header 12B + 每轨 88B + name + 8B/帧）；
- 加载/保存增加耗时日志（`LoadProject: ok tracks=2 ms=838`）。

## 验证

修复后真机冷启动：`LoadProject: ok tracks=2 ms=832~838`，应用正常进入界面，无 freeze/faultlog 记录。
