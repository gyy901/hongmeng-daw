# 图标 Symbol 库美化与顶栏三功能区重排报告

日期：2026-11-29　|　计划文档：[docs/plan/待验收/图标Symbol库美化与顶栏三功能区重排方案.md](../plan/待验收/图标Symbol库美化与顶栏三功能区重排方案.md)

## 一、用户需求

1. 应用内按钮图标太丑，用成熟图标库美化（不行才手写 SVG）；
2. 删除顶栏"多轨录音DAW"标题行；
3. 顶栏只保留三个功能：走带状态指示（图标）、当前音轨组、设置入口，并重排美化；
4. 真机未连接，先完成开发与编译，用户回来手动验收。

## 二、实施思路

- 方案对比（详见计划文档第三节）：**HarmonyOS Symbol（SymbolGlyph + sys.symbol.\*）** vs 第三方 SVG（Lucide/Tabler，stroke 换色困难+ArkUI SVG 子集风险） vs 手写 SVG（兜底）。选定 Symbol 库：
  - 本机 SDK（API 26）内置 **4042 个符号**，从 `sysResource.js`（编译权威名单）逐一核对所需图标全部存在；
  - 零图片资源文件、真矢量、`fontColor` 直通四套主题换色、符号名编译期校验（无真机也能验证）。
- 顶栏改三段式：左（状态图标+文字，layoutWeight(1)）/ 中（组胶囊固定内容宽）/ 右（设置图标按钮，layoutWeight(1)），左右对称撑开使胶囊严格居中。
- 顺带修正走带主按钮停止/播放态 **字色=底色**（themePrimary on themePrimary，原靠 Emoji 兜底渲染）的取色 bug，改为白字形。

## 三、代码改动说明

| 文件 | 改动 |
| --- | --- |
| `entry/src/main/ets/pages/Index.ets` | ① 顶栏重排：删"多轨录音DAW"，三功能区（状态 SymbolGlyph+文字 / "组 n/m" 胶囊 / `gearshape` 设置按钮 40×40 热区）；新增 `statusSymbol()`/`statusColor()`（停止=`stop_circle` 灰、播放=`play_fill` 主题色、暂停=`pause_fill` 主题色、录音=`record_circle` 红）。② 走带主按钮：`play_fill`/`pause_fill`（白）与 `stop_circle_fill`（红）。③ 跳开头 `backward_end_fill`；节拍器 `music`/`music_fill`（关/开，形状+颜色双信号，去掉 opacity hack）；空轨位 `plus`；循环水印 `repeat`+文字（保留 0.28 水印透明度）。 |
| `entry/src/main/ets/pages/SettingsPage.ets` | 返回 `chevron_left`（44 宽热区 Row）；倒计时步进按钮 `minus`/`plus`；主题选中 `checkmark`；设备行 `mic_fill`（替换 🎙 Emoji）。 |
| `entry/src/main/ets/pages/BpmDialog.ets` | BPM 步进按钮 `minus`/`plus`。 |
| `README.md` | 删除 `⟳`/`⏮` 字符表述；新增"顶栏"与"UI 图标"两节说明。 |

音轨卡 M/S 徽标为 DAW 通用字母约定（Mute/Solo），非图标，保留；REC 徽标 `●` 为文本字体字形（单色渲染稳定），保留。

## 四、检验结果

- **CLI 编译+签名通过**：`hvigorw assembleHap`（增量，BUILD SUCCESSFUL 7s），产物 `entry/build/default/outputs/default/entry-default-signed.hap`（3.3M）。所有 `sys.symbol.*` 引用编译期校验通过；仅剩既有 deprecated 警告（showToast/pushUrl/back/audio，与本次改动无关）。
- 备注：README §构建 中"CLI 无法签名"的表述与本次 macOS CLI 实测不符（本次 CLI 直接产出 signed 包）；该结论源自 Windows 环境的历史问题（docs/problems/已完成/HAP签名结论-CLI走IDE.md），暂不改写该节，待真机验证签名包可安装后再定。
- **真机 E2E 全项通过（ADL-AL00U / HarmonyOS 7.0.0.111，hdc install -r 安装签名包成功）**，uitest 驱动 + snapshot_display 截图逐项核对：
  - 顶栏：无"多轨录音DAW"字样；状态图标四态全部正确——停止=`stop_circle` 灰 / 播放=`play_fill`+文字蓝 / 暂停=`pause_fill`+文字蓝 / 录音=`record_circle`+文字红；组胶囊严格居中且随滑动 跟随 1/2→2/2；齿轮进入设置页。
  - 走带：三态图标正确（白 play_fill/pause_fill on 主题色圆、红 stop_circle_fill on 卡底+红边）；跳开头播放中点击→位置归零；节拍器开关形状+颜色双信号（music 灰↔music_fill 蓝）；长按 BPM 弹窗 minus/plus 正常。
  - 录音流：长按→录音态（顶栏红 record_circle、走带红 stop、状态栏黄麦亮起）→停止提交新轨（音轨13 39.7s 入列）；倒计时覆盖层（"即将开始录音/倒数/点按任意处取消"）出现且点按取消成功、取消后状态还原"已暂停"。
  - 图标细节：空轨位 plus+虚线框、循环水印 repeat+文字（0.28 透明度）、M/S 徽标、REC 均正常。
  - 四套主题换色：晨雾白（浅）/深空黑/暗夜紫/森林绿 主页+设置页截图全部正确，checkmark/齿轮/步进/麦克风等 fontColor 直通主题色（深色下 checkmark 裁剪放大复核为主题蓝）。
  - hilog：`DawUI` 日志正常（refreshTracks n=6 pages=2），无 error/fault/crash 记录。
  - 测试后已还原用户配置（主题晨雾白、倒计时 0）；测试录音产物（音轨13/14）保留在设备上与历史测试轨一致。
- **开发者手动核对确认测试通过**（2026-11-29）。计划文档移入 docs/plan/已完成/。

## 五、产物上传

- R2 上传**未执行**：`testkey.md` 缺失、`CLOUDFLARE_R2_*` 凭证环境变量未设置（与上一轮提交时的受阻状态相同）。凭证恢复后执行 `node tools/upload_r2.js entry/build/default/outputs/default/entry-default-signed.hap <key>` 补传。

## 六、下一步

1. 恢复凭证（testkey.md / `CLOUDFLARE_R2_*` 环境变量）后补传 R2：`node tools/upload_r2.js entry/build/default/outputs/default/entry-default-signed.hap <key>`。
2. 可选增强：SymbolGlyph 状态切换动画（`SymbolGlyphModifier` + effect），本次未启用。
