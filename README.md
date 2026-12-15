# 多轨录音 DAW（鸿蒙原生）

一个鸿蒙原生多轨录音应用：多轨录音、实时监听、实时自定义效果（压缩 / 失真 / Chorus / Reverb）与节拍器。UI 为 ArkTS，音频引擎为 C++ + OHAudio 原生 API（NAPI 桥接）。

## 功能（对应 design.md）

- **录音**：选中音轨后长按录音键=重录该轨（先清空）；再点已选中音轨取消选中，或点按「空音轨」虚线槽位选中空轨位（边框点亮），二者之后长按录音键=新建音轨录音。录音前倒计时 0~99 秒（默认 3，设置页可调）。
- **实时监听**：默认关闭（内置麦克风+扬声器外放会回授啸叫），设置页「录音监听」开关控制，录音中切换实时生效；开启后实时经该轨效果链输出（建议戴耳机）。
- **实时效果**：每轨独立压缩 / 失真 / Chorus / Reverb，长按音轨在弹窗中开关与调参，录音监听与回放同时生效。设置卡片为**修改即保存生效**（无保存/取消按钮，效果滑杆拖动实时试听），点卡片外区域完成；卡片底部提供「删除音轨」（二次确认；录音中拒绝删除）。
- **音轨手势**（圆角矩形卡片，一组 4 轨，左右滑切换组）：
  - 单击=选中，再点=取消选中；**长按**=改名/颜色/效果/删除音轨；**双击**=切换 播完即止/循环（选中态不变；循环轨有循环水印）；**下滑**=Mute；**上滑**=Solo；点按空轨位=选中/取消空轨位（下一轨录此处）。
- **走带**：短按=播放，播放/录音中短按=暂停，暂停后短按=继续播放；播放到主时长末尾自动停止，**停止/暂停停在末尾时再按播放=自动回到开头从头播放**；**长按=录音**，按住期间按钮上方显示「继续按住 · 开始录音」气泡并沿按钮外圈走满 550ms 环形进度，进入录音后气泡切换为「录音中 · 点按按钮停止并保存」展示约 3 秒；左侧跳到开头；右侧节拍器短按开关、长按调 BPM（40~300）。
- **顶栏**：三功能区——左=走带状态指示（停止/播放/暂停/录音，图标+文字随状态切换与着色）；中=当前音轨组胶囊（组 n/m）；右=设置页入口。
- **UI 图标**：全部使用 HarmonyOS Symbol 图标库（`SymbolGlyph` + `sys.symbol.*`，编译期校验符号名），矢量清晰且随主题（fontColor）换色，无外部图片资源。
- **播放条**：最底部 Slider 拖动切换播放位置（录音中禁用）。
- **设置页**：录音倒计时、录音监听开关（默认关）、颜色主题（4 套）、当前录音输入设备显示（麦克风/USB/内录等）。
- **持久化**：退出前台自动保存全部音轨与设置，启动自动恢复。

## 构建

依赖 DevEco Studio 26.0.1（HarmonyOS SDK API 26）。

```bash
# 注意：hvigor 要求工程路径为纯 ASCII。本仓库位于中文路径时，
# 先同步一份到 ASCII 目录（如 C:\hl_daw）再构建。
robocopy "F:\编程文件\鸿蒙daw" "C:\hl_daw" /E /XD build .hvigor oh_modules .cxx
cd C:\hl_daw
set DEVECO_SDK_HOME=C:\Program Files\Huawei\DevEco Studio\sdk
"C:\Program Files\Huawei\DevEco Studio\tools\node\node.exe" "C:\Program Files\Huawei\DevEco Studio\tools\hvigor\bin\hvigorw.js" --no-daemon assembleHap
# 产物：entry/build/default/outputs/default/entry-default-unsigned.hap
```

安装调试需要签名（DevEco > File > Project Structure > Signing Configs > 自动签名，需华为账号）。macOS 下用 DevEco 自带工具链的 CLI（hvigor）实测可直接产出 signed 包并 `hdc install`（2026-11-29 验证）：

```bash
export DEVECO_SDK_HOME=/Applications/DevEco-Studio.app/Contents/sdk
/Applications/DevEco-Studio.app/Contents/tools/node/bin/node \
  /Applications/DevEco-Studio.app/Contents/tools/hvigor/bin/hvigorw.js --mode module -p product=default assembleHap --no-daemon
# 产物：entry/build/default/outputs/default/entry-default-signed.hap
hdc install -r entry/build/default/outputs/default/entry-default-signed.hap
```

Windows 环境曾有 CLI 无法解密 IDE 私有加密签名密码的问题（详见 `docs/problems/已完成/HAP签名结论-CLI走IDE.md`），此时签名构建请在 DevEco IDE 内 Run/Build；模拟器安装 unsigned 包则可以直接 `hdc install`。

## 目录

- `entry/src/main/cpp/` —— C++ 音频引擎（见其 README.md）
- `entry/src/main/ets/` —— ArkTS UI
- `docs/` —— 计划 / 实施报告 / 问题记录 / 架构文档
- `tools/upload_r2.js` —— 构建产物上传 R2 脚本（凭证走环境变量）
- `testkey.md` —— 本地测试凭证（**不入库**，已 gitignore）

## 文档

- [docs/architecture.md](docs/architecture.md)：架构与引擎设计
- [docs/plan/待验收/多轨录音DAW-v1-实施计划.md](docs/plan/待验收/多轨录音DAW-v1-实施计划.md)：本轮计划
- [docs/tracking/](docs/tracking/)：每轮实施报告
- [docs/problems/](docs/problems/)：已知问题与卡点

## 许可

Apache-2.0
