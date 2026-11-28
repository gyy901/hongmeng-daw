# tools/ —— 工具脚本

| 脚本 | 说明 |
| --- | --- |
| `upload_r2.js` | 将构建产物上传到 Cloudflare R2（S3 兼容 API，AWS SigV4 手工签名，无第三方依赖） |

用法：

```bash
node tools/upload_r2.js <本地文件> <对象key>
```

凭证从环境变量读取（不要提交到仓库）：

- `CLOUDFLARE_R2_S3_ENDPOINT`
- `CLOUDFLARE_R2_BUCKET_NAME`
- `CLOUDFLARE_R2_ACCESS_KEY_ID`
- `CLOUDFLARE_R2_SECRET_ACCESS_KEY`

示例（产物上传）：

```bash
node tools/upload_r2.js entry/build/default/outputs/default/entry-default-unsigned.hap hongmeng-daw/1.0.0/entry-default-unsigned.hap
```
