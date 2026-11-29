# 图标 Symbol 库美化与顶栏三功能区重排方案

状态：已实施（2026-11-29，CLI 编译+签名通过），待用户真机验收（验收清单见第七节）

## 一、需求描述（用户原话要点）

1. 应用内按钮图标太丑（目前全是文本字符/Emoji：`▶ ⏸ ■ ⏮ 🥁 ⚙ ＋ ‹ ✓ 🎙`），要求美化。
2. 优先使用成熟图标库，实在不行手写 SVG。
3. 删除顶栏"多轨录音DAW"一行字。
4. 顶栏只保留三个功能：
   - ① 指示当前状态（停止/播放/录音等，每个状态用图标表示）；
   - ② 显示当前音轨组；
   - ③ 设置按钮（设置页入口）。
5. 顶栏重排美化。
6. 真机当前未连接，先完成开发与编译验证，用户回来手动验收。

## 二、现状盘点（图标使用点清单）

| 位置 | 现状 | 问题 |
| --- | --- | --- |
| 顶栏标题 | `多轨录音DAW` 文本 | 需求要求删除 |
| 顶栏设置入口 | `⚙` 文本字符 | 字符渲染风格随系统字体不定，无点击热区 |
| 走带主按钮 | `■ / ⏸ / ▶` 文本字符 | Emoji 渲染不可控；且停止/播放态字色=底色（themePrimary on themePrimary），观感差 |
| 跳到开头 | `⏮` Emoji | Emoji 彩色渲染与整体风格不符 |
| 节拍器 | `🥁` Emoji | 同上 |
| 空音轨位 | `＋` 文本字符 | 线条粗细不可控 |
| 循环水印 | `⟳ 循环` 文本字符 | 同上 |
| 设置页返回 | `‹` 文本字符 | 视觉单薄 |
| 设置页步进按钮 | `－`/`＋`（BPM 弹窗同） | 字符线条不可控 |
| 设置页主题选中 | `✓` 文本字符 | 同上 |
| 设置页设备行 | `🎙` Emoji | 彩色 Emoji 风格突兀 |

音轨卡 M/S 徽标为 DAW 领域通用字母约定（Mute/Solo），不属于图标，保留。

## 三、方案分析与对比

### 方案 A：HarmonyOS Symbol 图标库（SymbolGlyph 组件 + sys.symbol.*）（推荐）

- 鸿蒙生态官方矢量图标库，本机 SDK（compileSdkVersion 26.0.0）内置 **4042 个符号**，
  已从 `openharmony/ets/build-tools/ets-loader/sysResource.js` 提取全量名单逐一核对所需图标存在。
- 优点：
  - 零资源文件（不需要往 resources/base/media 塞 SVG/PNG）；
  - 真矢量、任意 DPI 清晰；
  - `fontColor` 直通主题色，深空黑/暗夜紫/森林绿/晨雾白四套主题自动适配；
  - 与系统字体渲染一致性最好（HarmonyOS 官方 UI 均用此库）；
  - 支持动画效果（本次不启用，留作后续）。
- 缺点：符号名写错会在编译期报错（反而是优点，编译期即可验证；无真机也能编译校验）。

### 方案 B：下载第三方图标库 SVG（Lucide / Tabler / Material）入 resources/base/media

- 优点：图标设计风格可自选。
- 缺点：
  - ArkUI `Image` 的 `fillColor` 只作用于 fill 路径，Lucide/Tabler 类 stroke 图标换色困难，
    每个颜色变体都要落一个文件（4 套主题 × 十几个图标 = 文件爆炸）；
  - ArkUI 对 SVG 支持为子集，stroke 系图标有渲染兼容风险；
  - 引入外部资源文件，需管理来源与许可。
- 结论：不如 A。

### 方案 C：手写 SVG

- 用户给定的兜底方案；A 可行，无需启用。
- 结论：仅当 A 中个别图标在真机渲染异常时再考虑。

### 最终决策

**采用方案 A（HarmonyOS Symbol / SymbolGlyph）**，全部图标点一次性替换，
无需任何手写 SVG 或外部资源文件。

## 四、图标映射表（最终决策明细）

| 功能点 | 现状 | 新图标 (sys.symbol.*) | 着色 |
| --- | --- | --- | --- |
| 顶栏-停止状态 | 无（标题字占位） | `stop_circle` | themeSubText |
| 顶栏-播放状态 | 无 | `play_fill` | themePrimary |
| 顶栏-暂停状态 | 无 | `pause_fill` | themePrimary |
| 顶栏-录音状态 | 无 | `record_circle` | themeRecord |
| 顶栏-设置入口 | `⚙` | `gearshape` | themeText，40×40 热区 |
| 走带主按钮-停止态 | `▶` | `play_fill` | 白（修正原字色=底色问题） |
| 走带主按钮-播放态 | `⏸` | `pause_fill` | 白 |
| 走带主按钮-录音态 | `■` | `stop_circle_fill` | themeRecord |
| 跳到开头 | `⏮` | `backward_end_fill` | themeText |
| 节拍器-开 | `🥁` | `music_fill` | themePrimary |
| 节拍器-关 | `🥁` | `music` | themeSubText |
| 空音轨位 | `＋` | `plus` | themeSubText |
| 循环水印 | `⟳` | `repeat` | 轨道色（保留水印透明度） |
| 设置页返回 | `‹` | `chevron_left` | themeText |
| 设置页/BPM 弹窗步进 | `－`/`＋` | `minus` / `plus` | themeText |
| 设置页主题选中 | `✓` | `checkmark` | themePrimary |
| 设置页设备行 | `🎙` | `mic_fill` | themeText |

状态-图标映射由 `statusSymbol()` / `statusColor()` 两个纯函数集中维护（switch 内字面量 `$r`，编译期可校验）。

## 五、顶栏新布局

```
┌──────────────────────────────────────────────────────┐
│ ●(icon) 录音中        〔 组 1/3 〕              [⚙]  │
└──────────────────────────────────────────────────────┘
   ←layoutWeight(1)→   固定内容宽     ←layoutWeight(1)→
```

- 三段式：左=状态指示（状态图标+状态文字，随走带状态切换/着色）；
  中=音轨组胶囊（themeCard 底圆角胶囊，保持原信息）；右=设置图标按钮。
- 左右两段 `layoutWeight(1)` 对称撑开，胶囊严格居中。
- 移除 `多轨录音DAW` 标题文本（需求 3）。
- 设置按钮 40×40 热区（原 `⚙` 无热区、易误触）。

## 六、实施清单

1. `Index.ets`
   - 新增 `statusSymbol()` / `statusColor()`；
   - 顶栏三段式重排（删标题、状态图标、组胶囊、设置图标按钮）；
   - TransportButton / 跳到开头 / 节拍器 / 空轨位 / 循环水印 图标替换；
   - 修正走带按钮停止/播放态字色=底色的取色 bug。
2. `SettingsPage.ets`：返回、步进按钮、主题选中、设备行图标替换。
3. `BpmDialog.ets`：步进按钮图标替换。
4. 本地 hvigorw 编译验证（无真机，编译期校验符号名与 ArkTS 类型）。
5. 文档同步：README.md 走带描述中的 `⏮` 字符表述；architecture.md 如有相关描述一并核对。
6. 实施报告写入 docs/tracking/；计划文档本轮结束后移入 待验收/（等用户真机验收）。

## 七、验收清单（用户真机验收用）

- [ ] 顶栏无"多轨录音DAW"字样；左侧状态图标+文字随 停止/播放/暂停/录音 正确切换与着色；
- [ ] 顶栏中部"组 n/m"胶囊居中显示，左右滑音轨页时数字跟随变化；
- [ ] 顶栏右侧齿轮图标点击进入设置页；
- [ ] 走带主按钮三态图标正确（白 play/pause、红 stop），点击/长按行为不回归（含录音倒计时取消）；
- [ ] ⏮ 跳开头、节拍器开关（长按 BPM 弹窗）不回归；
- [ ] 空轨位 plus 图标、循环水印 repeat 图标正常；
- [ ] 四套主题（深空黑/暗夜紫/森林绿/晨雾白）下所有图标着色正确；
- [ ] 设置页返回/步进/主题选中/设备行图标正常。

## 八、参考链接

- SymbolGlyph 组件文档：https://developer.huawei.com/consumer/cn/doc/harmonyos-references/ts-basic-components-symbolglyph
- HarmonyOS Symbol 图标库（在线浏览全部符号）：https://developer.huawei.com/consumer/cn/design/harmonyos-symbol/
- 本地符号名单（编译权威来源）：
  `/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/sysResource.js`（symbol 段，4042 项）
