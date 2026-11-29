# OHAudio 官方资料整理报告

日期：2026-11-29

## 需求

检索华为开发者联盟最新的 HarmonyOS 版本与 OHAudio 官方资料，以 Markdown 形式保存到 `docs/references/`，供后续音频功能开发和问题调试使用。

## 实施思路

- 以华为开发者联盟官方文档为权威来源，不采用社区二手结论。
- 明确区分最新正式 Release 与最新开发者尝鲜 Beta，避免混用 API 能力。
- 分别整理“官方资料索引”和“面向本项目的开发调试速查”。
- 将官方平台约束与项目实践分开描述，避免把经验误认为平台保证。
- 校验本地链接、外链和文档中的版本口径。

## 代码与文档改动

- 新增 `docs/references/README.md`，说明参考资料目录用途和维护约定。
- 新增 `docs/references/OHAudio官方资料索引-HarmonyOS-26.md`，汇总：
  - HarmonyOS 26.0.0 Release 与 26.0.1 Beta1 的版本结论。
  - API 26 SemVer 版本号规则。
  - OHAudio 播放、录制、低时延、耳返、焦点、路由、内录和音画同步指南。
  - OHAudio C API 头文件、关键接口起始版本和官方示例入口。
- 新增 `docs/references/OHAudio开发调试速查-HarmonyOS-26.md`，面向项目已有的 48 kHz、双声道、F32LE、常驻渲染/采集架构，整理开发约束、生命周期检查、症状排查、错误码、调试工具和日志字段建议。
- 更新 `docs/README.md`，增加参考资料入口。
- 修正 `docs/architecture.md` 中的 SDK 版本旧描述，使其与 `build-profile.json5` 的 26.0.0 配置一致。

## 检验结果

- 两份 OHAudio 文档共校验 47 个唯一外部官方链接，均返回 HTTP 200。
- 参考资料目录内全部本地 Markdown 链接校验通过。
- 历史录音闪退、录音停止死锁相关链接已指向 `docs/problems/已完成/` 和 `docs/plan/已完成/` 中的归档文件。
- `git diff --check` 通过。
- 本次仅修改文档，不涉及应用源码、构建产物或运行环境，无需重新编译 HAP。

## 下一步规划

- 在升级到 HarmonyOS 26.0.1 或更高版本时，先更新索引中的版本结论，再按速查文档中的回归清单验证 OHAudio 行为变化。
- 后续排查录音闪退、停止卡死和监听爆音时，可直接使用速查文档中的症状定位表和日志字段建议。
