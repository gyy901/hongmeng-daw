# 问题：模拟器系统镜像未下载，端到端测试暂无法进行

- 日期：2026-11-28
- 状态：待处理（疑似需要 IDE 交互/账号，非纯 CLI 可解）
- 记录人：AI Agent

## 问题描述

本机已安装 DevEco Studio 26.0.1.290，并且 Device Manager 中已创建模拟器实例 "Mate 90 Pro"（`%LOCALAPPDATA%/Huawei/Emulator/deployed/`），实例配置指向镜像路径 `system-image/HarmonyOS-7.0.1-B1/phone_all_x86/`，但该镜像**未下载**（`sdk` 目录下不存在 system-image）。因此 `hdc` 无法连接模拟器，应用的端到端（安装/录音/回放）测试无法执行。

## 背景

- 模拟器实例配置：`C:/Users/Administrator/AppData/Local/Huawei/Emulator/deployed/Mate 90 Pro/config.ini`
- 引导 Emulator.exe 直接启动会因缺镜像而失败；未找到公开的镜像离线下载 CLI 入口。
- DevEco 的 Device Manager 下载镜像通常在 IDE 图形界面中完成，可能需要华为账号登录与协议确认。

## 可选方案

1. 在 DevEco Studio 图形界面中打开 Device Manager → 下载 HarmonyOS 26 镜像 → 启动模拟器 → `hdc install` 安装 HAP（推荐）。
2. 使用真机（需 AGC 调试签名，见另一份问题记录）。
3. 若官方提供镜像离线包（zip），可直接解压到 `sdk/system-image/HarmonyOS-7.0.1-B1/phone_all_x86/`。

## 最终决策

本轮以「构建出 HAP 并上传 R2」为交付，端到端测试遗留到镜像就绪后执行。
后续步骤（拿到镜像后）：
1. 启动模拟器，`hdc list targets` 确认连接；
2. `hdc install entry-default-unsigned.hap`（若被拒签，先按签名问题文档解决签名）；
3. 按设计稿逐项验证：新轨录音/重录、监听、四效果、手势、节拍器、倒计时、设置页。
