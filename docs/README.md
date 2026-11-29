# docs/ —— 项目文档

| 目录/文件 | 说明 |
| --- | --- |
| `architecture.md` | 项目架构设计与引擎要点（与代码同步维护） |
| `plan/` | 计划文档，按状态流转：`待决策 → 待实施 → 实施中 → 待验收 → 已完成 / 已废弃` |
| `plan/待验收/多轨录音DAW-v1-实施计划.md` | v1 需求拆解、方案对比、接口/DSP 设计 |
| `tracking/` | 每轮任务的实施报告（需求、思路、改动、检验、下一步） |
| `problems/` | 问题/卡点记录：`待处理 / 已完成 / 已失效` |
| `references/` | 外部参考资料索引与开发调试摘要 |
| `references/OHAudio官方资料索引-HarmonyOS-26.md` | 华为官方 HarmonyOS 26 系列 OHAudio 版本、指南、头文件与示例入口 |
| `references/OHAudio开发调试速查-HarmonyOS-26.md` | OHAudio 开发约束、API 版本速查与 debug 清单 |

约定（见根目录 AGENTS.md）：

- 文档先于代码：动代码前先落 plan。
- 每轮代码修改结束写 tracking 报告。
- 意料之外的报错/卡点写 problems，注明状态流转。
