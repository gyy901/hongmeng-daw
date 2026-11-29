# HAP 安装报成功但设备上包不存在：签名 profile 包名不匹配

- 日期：2026-11-29
- 状态：已解决
- 发现：AI Agent（本轮真机部署时）

## 问题现象

`hdc install` 与设备侧 `bm install -r -p` 均报 "install bundle successfully"，但 `bm dump -a` 始终查不到 `com.daw.multitrack`，`bm dump -n` 报 "failed to get information"，`aa start` 报 10104001（ability not installed）。无任何显式错误码。

## 排查过程

1. 卸载重装、file send + bm install 均复现"成功但不存在"。
2. 对比设备现存应用：`bm dump -a` 只有 `com.gyy.daw`。
3. 解析仓库使用的调试签名材料 `~/.ohos/config/default_hongmeng-daw_*.p7b`（PKCS#7 内嵌 profile JSON）：

```
"bundle-info": { "bundle-name": "com.gyy.daw", ... }
```

profile 绑定包名 **com.gyy.daw**，而 `AppScope/app.json5` 是 **com.daw.multitrack**（v1 提交即如此）→ 本地 SignHap 能签出包，但设备侧验签/profile 校验不通过，安装被静默丢弃（bm 仍回显 success，误导性强）。

## 结论与解决

- 仓库 bundleName 从 v1 起就与 IDE 生成并注册的调试 profile 不匹配；此前轮次真机验证实际均以 com.gyy.daw 进行（该包含用户 34.9MB 项目数据）。
- 解决：`AppScope/app.json5` bundleName 改为 `com.gyy.daw`，重签后安装即出现在 `bm dump -a`。
- 决策记录：docs/plan/实施中/录音计时漂移修复-监听开关-删除音轨-实施计划.md「过程决策」节。

## 教训

- "install bundle successfully" 不能作为安装成功依据，必须以 `bm dump -n <bundle>` 查到实体为准。
- 换签名材料/换机器后，profile 绑定的 bundle-name、device-ids（UDID）都要和工程配置、目标设备对一遍。
- 快速鉴别手段：`strings <*.p7b> | grep bundle-name`。
