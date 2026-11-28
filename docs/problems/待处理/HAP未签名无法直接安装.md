# 问题：HAP 未签名，无法直接安装到模拟器/真机

- 日期：2026-11-28
- 状态：待处理
- 记录人：AI Agent

## 问题描述

`assembleHap` 产出 `entry-default-unsigned.hap`（构建时提示 `No signingConfig found for product default`）。HarmonyOS 运行环境的调试签名需要 AGC（AppGallery Connect）颁发的调试 profile/cert，而本环境没有华为账号登录，DevEco 的「自动签名」无法执行。构建产物无法直接 `hdc install`。

## 背景

- 本机无 AGC 登录凭证；仓库 `testkey.md` 中也没有华为开发者账号凭证。
- OpenHarmony runtime 的本地自签路径不适用于 HarmonyOS runtime（模拟器是 HarmonyOS 镜像）。
- 未在 DevEco 安装目录中找到独立的 hap-sign-tool 可执行/Jar（仅 IDE 内置签名流程）。

## 可选方案

1. （推荐）在有华为账号的环境里用 DevEco Studio「File > Project Structure > Signing Configs > Automatically generate signature」生成调试签名材料，再回填 `build-profile.json5` 的 `signingConfigs` 重新构建。
2. 若后续拿到 AGC 的调试证书（.cer/.p7b/.p12），手工配置 signingConfigs：
   ```json5
   "signingConfigs": [{
     "name": "default",
     "material": {
       "certpath": "xxx.cer", "storePassword": "***", "keyAlias": "debug",
       "keyPassword": "***", "profile": "xxx.p7b", "signAlg": "SHA256withECDSA",
       "storeFile": "xxx.p12"
     }
   }]
   ```
3. 仅分发 unsigned HAP，由使用者自行签名安装。

## 最终决策

本轮交付 unsigned 包（已上传 R2），签名步骤在文档中写明操作路径；待使用者提供账号/证书后按方案 1 补齐。
