# 问题：CLI 无法解密 IDE 自动签名的密码（签名构建走 IDE）

- 日期：2026-11-29
- 状态：已定位结论（替代路径明确）
- 记录人：AI Agent

## 问题描述

DevEco「自动签名」已成功执行（AGC 调试证书 + profile 已申请并下载，材料在 `~/.ohos/config/default_hl_daw_*.p12/.p7b/.cer`，签名配置写入工程 `.sign/sign-config.json5`）。但 **hvigor CLI 构建在 SignHap 阶段失败**：`Signature material verification failed, as: Unsupported state or unable to authenticate data`——无法解密 `.sign/sign-config.json5` 中的加密密码。

## 调查过程与结论（2026-11-29）

1. hvigor（Node 侧）解密算法已完整还原并**验证正确**：对插件内置密文 `res/material/zb/de` 可成功解出默认密码（AES-128-GCM，密钥由 material 目录 fd/ac/ce 派生，PBKDF2-HMAC-SHA256 1 万次）。
2. 对用户密文（43 字节 blob：4B 长度 + 12B IV + 11 字符明文 + 16B tag）穷举了两个 material 目录（`~/.ohos/config/material`、`DevEcoStudio26.0/options/data2/material`）× 全部派生变体（rootKey/workKey × 原始字节/UTF-8 回转/hex/base64 编码 × sha256/sha1/sha512 × IV 8~20）均失败。
3. 反编译确认：IDE 用 `hwlib.jar` 的 Java 版 `KeyManager`（算法框架相同但实现细节/组件版本不同），p12 密码是 **IDE 会话内随机生成**（`CommonUtil.getDebugData()`，每次 IDE 进程启动重新随机），持久化依赖 IDE 私有加密。
4. **结论：CLI（hvigor）无法解密 IDE 加密的签名密码，属设计使然；签名构建只能在 DevEco IDE 内完成**（IDE 把明文密码经 hvigor overrides 参数传入，不落盘）。

## 当前有效路径

| 场景 | 路径 |
| --- | --- |
| IDE 内构建/运行（推荐） | DevEco 打开 `C:\hl_daw` → 直接 Run/Build，自动签名生效（IDE 进程需保持 00:11 签名时的会话；当前仍在运行） |
| 模拟器安装 | **官方明确：模拟器安装 HAP 可跳过签名**（见 IDE 日志提示），unsigned 包可直接 `hdc install` |
| 真机安装 | 需在 IDE 内签名后安装（AGC profile 已绑定该证书） |

## 注意事项

- 若 DevEco 重启过（IDE 进程更换），旧 p12 的密码即失联；届时在 IDE 里重新跑一次自动签名（会删除旧证书/重新生成材料）即可自愈。
- `build-profile.json5` 中不要手工写 `"signingConfig": "default"` 引用 `.sign/sign-config.json5`：CLI 构建会在 SignHap 阶段解密失败而中断（本轮已回退）；IDE 构建走 overrides 参数不受影响。
- `.sign/sign-config.json5` 含加密密码（仅本机可解），不应提交仓库（已在 .gitignore）。

## 后续更新（2026-11-29 下午）：CLI 签名已可用，本结论失效

IDE 重新执行自动签名后，材料变为 `~/.ohos/config/default_hongmeng-daw_*.p12/.p7b/.cer`，签名配置（含 IDE 加密的 keyPassword/storePassword，`0000001B...` 前缀串）直接写入工程 `build-profile.json5` 的 `signingConfigs`。该配置下 **CLI `hvigorw assembleHap` 的 SignHap 阶段可正常解密签名**（当日连续 3 轮构建均 BUILD SUCCESSFUL，产物 `entry-default-signed.hap` 真机 `hdc install` 成功）。原文结论仅适用于旧的 `.sign/sign-config.json5` 材料。注意：`build-profile.json5` 内含签名材料路径与加密密码，未提交仓库。
