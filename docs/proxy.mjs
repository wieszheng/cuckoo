#!/usr/bin/env node
/**
 * Cuckoo 配置台 · 零依赖同源代理
 * ---------------------------------------------------------------------------
 * 为什么需要它：
 *   设备只提供 http://<host>:80/api/v1/*。浏览器从 file://（origin: null）或
 *   https 页面访问 192.168.x.x 会触发本地网络访问 / 混合内容拦截，即使固件
 *   按 API.md §1.3 返回了完整 CORS 头也可能失败。把页面和 API 放到同一个
 *   origin 上，跨域问题就从根上消失了。
 *
 *   Browser ──同源──> 127.0.0.1:<listen>/            (本进程托管 config.html)
 *           ──同源──> 127.0.0.1:<listen>/api/v1/*    (本进程原样转发到设备)
 *                                    └──HTTP──> http://<device>/api/v1/*
 *
 * 用法：
 *   node proxy.mjs 192.168.1.50                 # 设备 IP，本机监听 8788
 *   node proxy.mjs NeoClock_a1b2c3.local       # mDNS 名（解析不了时请改用 IP）
 *   node proxy.mjs 192.168.1.50:8080 9000      # 设备非 80 端口 + 自定义本机端口
 *   node proxy.mjs --device=192.168.1.50 --listen=8788 --token=xxxxxxxx
 *   CUCKOO_DEVICE=192.168.1.50 node proxy.mjs  # 也可用环境变量
 *
 * 然后打开 http://127.0.0.1:8788/ —— 页面会自动识别代理并连接设备。
 * 也可用 ?host= 参数让页面走直连：http://127.0.0.1:8788/?mode=direct&host=192.168.1.50
 *
 * 安全：只监听 127.0.0.1（不把设备暴露到局域网）；只转发 /api/v1/*；
 *       设备地址只能由启动参数指定，请求方无法改写（防 SSRF）。
 * 依赖：仅 Node.js 内置模块，Node 16+ 即可，不需要 npm install。
 */
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const HTML_PATH = path.join(HERE, 'config.html');
const TIMEOUT_MS = 8000;

const HELP = `Cuckoo 配置台 · 同源代理（零依赖）

  node proxy.mjs <设备地址> [本机端口]

  设备地址   192.168.1.50 / 192.168.1.50:8080 / NeoClock_xxxxxx.local / 完整 URL
  本机端口   默认 8788

  可选参数   --device=<addr>  --listen=<port>  --token=<apiToken>
  环境变量   CUCKOO_DEVICE / CUCKOO_PORT / CUCKOO_TOKEN

示例
  node proxy.mjs 192.168.1.50
  然后打开 http://127.0.0.1:8788/
`;

const argv = process.argv.slice(2);
if (argv.some(a => a === '-h' || a === '--help')) { console.log(HELP); process.exit(0); }

let deviceArg = process.env.CUCKOO_DEVICE || '';
let listenArg = process.env.CUCKOO_PORT || '';
let cliToken = process.env.CUCKOO_TOKEN || '';
const positional = [];
for (const a of argv) {
  if (a.startsWith('--device=')) deviceArg = a.slice(9);
  else if (a.startsWith('--listen=') || a.startsWith('--port=')) listenArg = a.split('=')[1];
  else if (a.startsWith('--token=')) cliToken = a.slice(8);
  else if (!a.startsWith('-')) positional.push(a);
}
deviceArg = deviceArg || positional[0] || '';
listenArg = listenArg || positional[1] || '8788';

/** 与页面 normalizeBase 同款归一化：接受裸 IP / 带端口 / .local / 完整 URL */
function parseDevice(v) {
  let s = String(v || '').trim();
  if (!s) return null;
  if (/^https:\/\//i.test(s)) s = 'http://' + s.slice(8);   // 设备只有 HTTP
  if (!/^https?:\/\//i.test(s)) s = 'http://' + s;
  s = s.replace(/\/+$/, '').replace(/\/api\/v\d+(?:\/.*)?$/i, '').replace(/\/+$/, '');
  try {
    const u = new URL(s);
    if (!u.hostname) return null;
    return { hostname: u.hostname, port: Number(u.port) || 80, host: u.host, display: u.origin };
  } catch { return null; }
}

const DEVICE = parseDevice(deviceArg);
const LISTEN_PORT = Number(listenArg) || 8788;
if (!DEVICE) {
  console.error('缺少或无效的设备地址。\n');
  console.error(HELP);
  process.exit(1);
}

function sendJson(res, status, obj, extra = {}) {
  if (res.headersSent) return;
  res.writeHead(status, {
    'content-type': 'application/json; charset=utf-8',
    'cache-control': 'no-store',
    'access-control-allow-origin': '*',
    ...extra
  });
  res.end(JSON.stringify(obj));
}
function sendError(res, status, code, message) {
  sendJson(res, status, { error: { code, message } });
}
function readBody(req) {
  return new Promise(resolve => {
    const chunks = [];
    let size = 0;
    req.on('data', c => {
      size += c.length;
      if (size > 2 * 1024 * 1024) {          // 远高于图标 32 KB 上限，防误用
        resolve(Buffer.alloc(0));
        req.destroy();
      } else chunks.push(c);
    });
    req.on('end', () => resolve(Buffer.concat(chunks)));
    req.on('error', () => resolve(Buffer.alloc(0)));
  });
}

/** 原样转发 /api/v1/*：方法、路径与 query、Content-Type、二进制 body 全部保留 */
async function handleApi(req, res) {
  const body = await readBody(req);
  const headers = { host: DEVICE.host, accept: 'application/json' };
  if (req.headers['content-type']) headers['content-type'] = String(req.headers['content-type']);
  const token = req.headers['x-auth-token'] || cliToken;
  if (token) headers['x-auth-token'] = String(token);
  if (body.length) headers['content-length'] = body.length;

  const upstream = http.request({
    hostname: DEVICE.hostname,
    port: DEVICE.port,
    method: req.method,
    path: req.url,                            // 含 ?token= / 查询参数
    headers,
    timeout: TIMEOUT_MS
  }, up => {
    const out = {
      'content-type': up.headers['content-type'] || 'application/json; charset=utf-8',
      'cache-control': 'no-store',
      'access-control-allow-origin': '*'
    };
    if (up.headers['content-length']) out['content-length'] = up.headers['content-length'];
    res.writeHead(up.statusCode || 502, out);
    up.pipe(res);
  });

  upstream.on('timeout', () => upstream.destroy(new Error('upstream timeout')));
  upstream.on('error', err => {
    let msg = `转发失败：${err.message}`;
    if (err.code === 'ENOTFOUND')
      msg = `无法解析 ${DEVICE.hostname}。mDNS .local 在 Node 里经常解析不了，请改用设备 IP（开机滚屏或路由器后台可查）。`;
    else if (err.code === 'ECONNREFUSED')
      msg = `${DEVICE.display} 拒绝连接：确认 IP 正确、设备已联网、端口 ${DEVICE.port} 正确。`;
    else if (err.code === 'EHOSTUNREACH' || err.code === 'ENETUNREACH')
      msg = `${DEVICE.display} 不可达：确认电脑与设备在同一网段，防火墙未放行阻断。`;
    else if (/timeout/i.test(err.message))
      msg = `${DEVICE.display} 在 ${TIMEOUT_MS / 1000}s 内无响应：设备可能正忙或离线。`;
    sendError(res, 502, 'proxyUpstreamError', msg);
  });

  if (body.length) upstream.write(body);
  upstream.end();
}

function serveHtml(res, headOnly) {
  let html;
  try { html = fs.readFileSync(HTML_PATH, 'utf8'); }
  catch {
    return sendError(res, 500, 'storageError', `找不到同目录的 config.html：${HTML_PATH}`);
  }
  // 注入设备信息，让页面自动切到代理模式并连接
  const payload = JSON.stringify({
    device: DEVICE.display.replace(/^https?:\/\//, ''),
    port: LISTEN_PORT
  }).replace(/</g, '\\u003c');
  const inject = `<script>window.__CUCKOO_PROXY__=${payload};</script>`;
  html = html.includes('</head>')
    ? html.replace('</head>', inject + '\n</head>')
    : inject + html;
  res.writeHead(200, {
    'content-type': 'text/html; charset=utf-8',
    'content-length': Buffer.byteLength(html),
    'cache-control': 'no-store'
  });
  res.end(headOnly ? undefined : html);
}

const server = http.createServer((req, res) => {
  let pathname;
  try { pathname = new URL(req.url, `http://127.0.0.1:${LISTEN_PORT}`).pathname; }
  catch { return sendError(res, 400, 'invalidJson', '无法解析请求路径'); }

  if (pathname === '/__proxy/info')
    return sendJson(res, 200, {
      proxy: true, device: DEVICE.display, listen: LISTEN_PORT,
      html: path.basename(HTML_PATH), node: process.version
    });

  if (pathname === '/favicon.ico') { res.writeHead(204); return res.end(); }

  if (pathname.startsWith('/api/v1/')) {
    if (req.method === 'OPTIONS') {
      res.writeHead(204, {
        'access-control-allow-origin': '*',
        'access-control-allow-methods': 'GET,POST,PUT,PATCH,DELETE,OPTIONS',
        'access-control-allow-headers': 'Content-Type, X-Auth-Token',
        'access-control-max-age': '600'
      });
      return res.end();
    }
    return handleApi(req, res);
  }

  if (pathname === '/' || pathname === '/config.html' || pathname === '/index.html') {
    if (req.method !== 'GET' && req.method !== 'HEAD')
      return sendError(res, 405, 'methodNotAllowed', '配置页只支持 GET / HEAD');
    return serveHtml(res, req.method === 'HEAD');
  }

  return sendError(res, 404, 'notFound', `未知路径 ${pathname}；本代理只托管配置页与 /api/v1/*`);
});

server.on('error', err => {
  if (err.code === 'EADDRINUSE')
    console.error(`本机端口 ${LISTEN_PORT} 已被占用，换一个：node proxy.mjs ${deviceArg} ${LISTEN_PORT + 1}`);
  else console.error('代理启动失败：', err.message);
  process.exit(1);
});

server.listen(LISTEN_PORT, '127.0.0.1', () => {
  console.log('');
  console.log('  Cuckoo 配置台 · 同源代理');
  console.log(`  设备      ${DEVICE.display}`);
  console.log(`  本机      http://127.0.0.1:${LISTEN_PORT}/`);
  console.log(`  页面      ${HTML_PATH}`);
  console.log(`  Node      ${process.version} · 仅绑定回环地址 · Ctrl+C 停止`);
  if (DEVICE.hostname.toLowerCase().endsWith('.local'))
    console.log('  注意      .local 为 mDNS 名，若下面探测失败请改用设备 IP');
  console.log('');
  probe();
});

/** 启动时做一次可达性探测，让用户立刻知道 IP 填对没有（不阻塞启动） */
function probe() {
  const r = http.request({
    hostname: DEVICE.hostname, port: DEVICE.port,
    path: '/api/v1/version', method: 'GET', timeout: 2500
  }, up => {
    let buf = '';
    up.on('data', c => { buf += c; });
    up.on('end', () => {
      console.log(`  设备探测  ✓ HTTP ${up.statusCode} ${buf.slice(0, 90).replace(/\s+/g, ' ')}`);
      if (up.statusCode === 401) console.log('  提示      设备已开启鉴权，请在页面顶栏填入令牌');
    });
  });
  r.on('timeout', () => r.destroy(new Error('timeout')));
  r.on('error', e => console.log(`  设备探测  ✗ ${e.code || e.message}（页面仍可打开，连接时会给出具体诊断）`));
  r.end();
}
