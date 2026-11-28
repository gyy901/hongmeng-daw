// upload_r2.js — 将文件上传到 Cloudflare R2（S3 兼容 API，AWS SigV4 签名）
// 用法：
//   node tools/upload_r2.js <本地文件> <对象key>
// 凭证通过环境变量传入（不要写进本文件或提交仓库）：
//   CLOUDFLARE_R2_S3_ENDPOINT, CLOUDFLARE_R2_BUCKET_NAME,
//   CLOUDFLARE_R2_ACCESS_KEY_ID, CLOUDFLARE_R2_SECRET_ACCESS_KEY
'use strict';

const crypto = require('crypto');
const fs = require('fs');
const https = require('https');

function sha256Hex(data) {
  return crypto.createHash('sha256').update(data).digest('hex');
}

function hmac(key, data) {
  return crypto.createHmac('sha256', key).update(data).digest();
}

function putObject(endpoint, bucket, key, body, accessKey, secretKey) {
  const url = new URL(endpoint);
  const host = url.host;
  const uri = `/${bucket}/${key}`;
  const now = new Date();
  const amzDate = now.toISOString().replace(/[:-]|\.\d{3}/g, ''); // YYYYMMDDTHHMMSSZ
  const dateStamp = amzDate.slice(0, 8);
  const payloadHash = sha256Hex(body);
  const region = 'auto';
  const service = 's3';

  const canonicalHeaders =
    `host:${host}\n` +
    `x-amz-content-sha256:${payloadHash}\n` +
    `x-amz-date:${amzDate}\n`;
  const signedHeaders = 'host;x-amz-content-sha256;x-amz-date';
  const canonicalRequest =
    `PUT\n${uri}\n\n${canonicalHeaders}\n${signedHeaders}\n${payloadHash}`;
  const scope = `${dateStamp}/${region}/${service}/aws4_request`;
  const stringToSign =
    `AWS4-HMAC-SHA256\n${amzDate}\n${scope}\n${sha256Hex(canonicalRequest)}`;
  const signingKey = hmac(hmac(hmac(hmac(`AWS4${secretKey}`, dateStamp), region), service), 'aws4_request');
  const signature = crypto.createHmac('sha256', signingKey).update(stringToSign).digest('hex');
  const authorization =
    `AWS4-HMAC-SHA256 Credential=${accessKey}/${scope}, ` +
    `SignedHeaders=${signedHeaders}, Signature=${signature}`;

  const options = {
    hostname: host,
    port: 443,
    path: uri,
    method: 'PUT',
    headers: {
      'Host': host,
      'x-amz-content-sha256': payloadHash,
      'x-amz-date': amzDate,
      'Authorization': authorization,
      'Content-Length': body.length,
    },
  };

  return new Promise((resolve, reject) => {
    const req = https.request(options, (res) => {
      const chunks = [];
      res.on('data', (c) => chunks.push(c));
      res.on('end', () => {
        const text = Buffer.concat(chunks).toString('utf8');
        if (res.statusCode >= 200 && res.statusCode < 300) {
          resolve({ status: res.statusCode, etag: res.headers.etag || '' });
        } else {
          reject(new Error(`HTTP ${res.statusCode}: ${text}`));
        }
      });
    });
    req.on('error', reject);
    req.write(body);
    req.end();
  });
}

async function main() {
  const [, , localFile, objectKey] = process.argv;
  const endpoint = process.env.CLOUDFLARE_R2_S3_ENDPOINT;
  const bucket = process.env.CLOUDFLARE_R2_BUCKET_NAME;
  const accessKey = process.env.CLOUDFLARE_R2_ACCESS_KEY_ID;
  const secretKey = process.env.CLOUDFLARE_R2_SECRET_ACCESS_KEY;
  if (!localFile || !objectKey) {
    console.error('用法: node tools/upload_r2.js <本地文件> <对象key>');
    process.exit(1);
  }
  if (!endpoint || !bucket || !accessKey || !secretKey) {
    console.error('缺少凭证环境变量: CLOUDFLARE_R2_S3_ENDPOINT / CLOUDFLARE_R2_BUCKET_NAME / CLOUDFLARE_R2_ACCESS_KEY_ID / CLOUDFLARE_R2_SECRET_ACCESS_KEY');
    process.exit(1);
  }
  const body = fs.readFileSync(localFile);
  console.log(`上传 ${localFile} (${(body.length / 1024 / 1024).toFixed(2)} MB) -> ${bucket}/${objectKey}`);
  const result = await putObject(endpoint, bucket, objectKey, body, accessKey, secretKey);
  console.log(`上传成功: HTTP ${result.status}, ETag=${result.etag}`);
}

main().catch((e) => {
  console.error(`上传失败: ${e.message}`);
  process.exit(1);
});
