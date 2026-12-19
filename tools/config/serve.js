#!/usr/bin/env node
/**
 * Cuckoo 配置台 —— 本地同源代理
 *
 * 解决的问题：从 file:// 打开配置页时，浏览器直连 http://<设备IP> 会被
 * CORS / Private Network Access 策略拦截。本服务把配置页和 API 放在同一个
 * origin 下，浏览器只访问本机，由服务端把 /api/v1/* 转发到设备 IP。
 *
 * 用法：
 *   node serve.js                              # 默认 8080，监听 0.0.0.0
 *   node serve.js 9000                        # 指定端口
 *   node serve.js --device 192.168.1.42       # 预置默认设备（页面不填地址时生效）
 *   node serve.js --host 127.0.0.1            # 只允许本机访问
 *   node serve.js --allow-any-host            # 放开目标主机白名单（谨慎）
 *
 * 页面里填的「设备地址」通过 X-Device-Host 头传给本服务；也支持
 * ?__host=192.168.1.42 或 ?device= 参数（后者由页面预填到输入框）。
 * 零第三方依赖，只需要 Node.js 18+。
 */
'use strict';

const http = require('node:http');
const os = require('node:os');
const fs = require('node:fs');
const path = require('node:path');

const argv = process.argv.slice(2);
const flag = (name, fallback) => {
  const i = argv.indexOf(name);
  return i >= 0 && argv[i + 1] && !argv[i + 1].startsWith('--') ? argv[i + 1] : fallback;
};
const positionalPort = argv.find(a => /^\d{2,5}$/.test(a));
const PORT = Number(flag('--port', positionalPort || process.env.CUCKOO_PORT || 8080));
const BIND = flag('--host', process.env.CUCKOO_BIND || '0.0.0.0');
const DEFAULT_DEVICE = flag('--device', process.env.CUCKOO_DEVICE || '');
const ALLOW_ANY_HOST = argv.includes('--allow-any-host');
const HTML_PATH = path.join(__dirname, 'index.html');

const CORS = {
  'Access-Control-Allow-Origin': '*',
  'Access-Control-Allow-Methods': 'GET,POST,PUT,PATCH,DELETE,OPTIONS',
  'Access-Control-Allow-Headers': '*',
  'Access-Control-Allow-Private-Network': 'true',
  'Access-Control-Max-Age': '600'
};

function sendJson(res, status, obj, extra = {}) {
  const buf = Buffer.from(JSON.stringify(obj));
  res.writeHead(status, Object.assign({
    'Content-Type': 'application/json; charset=utf-8',
    'Content-Length': buf.length,
    'Cache-Control': 'no-store'
  }, CORS, extra));
  res.end(buf);
}

function proxyError(res, status, message) {
  sendJson(res, status, { error: { code: 'proxyError', message } });
}

/** 只允许局域网/本机地址，避免把代理变成任意地址的 SSRF 跳板 */
function isLocalHost(h) {
  if (h === 'localhost' || h.endsWith('.local') || h.endsWith('.lan') ||
      h.endsWith('.internal') || h.endsWith('.home.arpa')) return true;
  if (h.startsWith('[') || h.includes(':')) {           // IPv6 链路本地 / ULA / 回环
    return /^\[?(::1|f[cd][0-9a-f]{2}:|fe[89ab][0-9a-f]:)/i.test(h);
  }
  const m = h.match(/^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/);
  if (!m) return false;
  const o = m.slice(1).map(Number);
  if (o.some(n => n > 255)) return false;
  const [a, b] = o;
  return a === 127 || a === 10 || (a === 192 && b === 168) ||
         (a === 172 && b >= 16 && b <= 31) || (a === 169 && b === 254);
}

/** 把页面填的地址解析成 {hostname, port}；拒绝凭据、路径与非 http 协议 */
function parseDevice(raw) {
  let s = String(raw || '').trim();
  if (!s) return null;
  if (!/^https?:\/\//i.test(s)) s = 'http://' + s;
  let u;
  try { u = new URL(s); } catch (_) { return null; }
  if (u.protocol !== 'http:' || u.username || u.password) return null;
  if ((u.pathname && u.pathname !== '/') || u.search || u.hash) return null;
  const hostname = u.hostname;
  if (!hostname || (!ALLOW_ANY_HOST && !isLocalHost(hostname.toLowerCase()))) return null;
  const port = u.port ? Number(u.port) : 80;
  if (!(port > 0 && port <= 65535)) return null;
  return { hostname, port };
}

function lanAddresses() {
  const out = [];
  for (const list of Object.values(os.networkInterfaces())) {
    for (const n of list || []) {
      if (n.family === 'IPv4' && !n.internal) out.push(n.address);
    }
  }
  return [...new Set(out)];
}

function serveIndex(res) {
  fs.readFile(HTML_PATH, (err, buf) => {
    if (err) return proxyError(res, 500, '找不到 index.html：' + err.message);
    res.writeHead(200, {
      'Content-Type': 'text/html; charset=utf-8',
      'Content-Length': buf.length,
      'Cache-Control': 'no-store'
    });
    res.end(buf);
  });
}

function forward(req, res, upstreamPath, deviceRaw) {
  const target = parseDevice(deviceRaw);
  if (!target) {
    return proxyError(res, 400,
      '设备地址无效或未填写。请在页面顶部填入时钟的局域网 IP（如 192.168.1.42 或 192.168.1.42:80）；' +
      '本代理默认只转发到本机 / 私网地址，需要其他地址请加 --allow-any-host。');
  }
  const self = [BIND, '127.0.0.1', 'localhost', ...lanAddresses()].map(x => String(x).toLowerCase());
  if (target.port === PORT && self.includes(target.hostname.toLowerCase())) {
    return proxyError(res, 400, '设备地址指向了本地代理自身，请改填时钟的局域网 IP（不是本页的地址）。');
  }

  const chunks = [];
  let size = 0, tooLarge = false;
  req.on('data', c => {
    size += c.length;
    if (size > 2 * 1024 * 1024) {
      if (!tooLarge) { tooLarge = true; proxyError(res, 413, '请求体超过 2 MB 上限'); }
      req.destroy();
      return;
    }
    chunks.push(c);
  });
  req.on('error', () => {});
  req.on('end', () => {
    if (tooLarge) return;
    const body = Buffer.concat(chunks);
    const headers = {
      Host: target.port === 80 ? target.hostname : target.hostname + ':' + target.port
    };
    if (req.headers['content-type']) headers['Content-Type'] = req.headers['content-type'];
    if (req.headers['x-auth-token']) headers['X-Auth-Token'] = req.headers['x-auth-token'];
    if (body.length) headers['Content-Length'] = body.length;

    const up = http.request({
      hostname: target.hostname,
      port: target.port,
      path: upstreamPath,
      method: req.method,
      headers,
      timeout: 12000,
      agent: false
    }, r => {
      const out = [];
      r.on('data', c => out.push(c));
      r.on('end', () => {
        const buf = Buffer.concat(out);
        res.writeHead(r.statusCode || 502, Object.assign({
          'Content-Type': r.headers['content-type'] || 'application/json; charset=utf-8',
          'Content-Length': buf.length,
          'Cache-Control': 'no-store',
          'X-Cuckoo-Device': target.hostname + ':' + target.port
        }, CORS));
        res.end(buf);
      });
    });
    up.on('timeout', () => up.destroy(new Error('设备响应超时')));
    up.on('error', e => {
      if (!res.headersSent) {
        proxyError(res, 502, '无法连接设备 ' + target.hostname + ':' + target.port + '：' + (e.message || e.code || '网络错误'));
      } else res.end();
    });
    up.end(body);
  });
}

const server = http.createServer((req, res) => {
  let u;
  try { u = new URL(req.url, 'http://localhost'); } catch (_) { return proxyError(res, 400, 'bad request'); }

  if (req.method === 'OPTIONS') {
    res.writeHead(204, CORS);
    return res.end();
  }

  if (u.pathname === '/' || u.pathname === '/index.html') return serveIndex(res);
  if (u.pathname === '/favicon.ico') { res.writeHead(204, CORS); return res.end(); }

  if (u.pathname === '/__cuckoo__/proxy') {
    return sendJson(res, 200, {
      ok: true, mode: 'proxy', version: 1,
      defaultDevice: DEFAULT_DEVICE || null,
      lan: lanAddresses(),
      allowAnyHost: ALLOW_ANY_HOST
    });
  }

  if (u.pathname.startsWith('/api/v1')) {
    // 去掉仅供代理使用的内部参数，其余路径与 query 原样透传
    const q = new URLSearchParams(u.search);
    const queryDevice = q.get('__host');
    q.delete('__host');
    const qs = q.toString();
    const upstreamPath = u.pathname + (qs ? '?' + qs : '');
    const deviceRaw = req.headers['x-device-host'] || queryDevice || DEFAULT_DEVICE;
    return forward(req, res, upstreamPath, deviceRaw);
  }

  return proxyError(res, 404, 'notFound: ' + u.pathname);
});

server.on('clientError', (err, socket) => {
  if (socket.writable) socket.end('HTTP/1.1 400 Bad Request\r\n\r\n');
});

server.listen(PORT, BIND, () => {
  const lines = [
    '',
    '  Cuckoo 配置台 · 本地代理已启动',
    '  ─────────────────────────────────────────────',
    '  本机访问：  http://127.0.0.1:' + PORT
  ];
  for (const ip of lanAddresses()) lines.push('  局域网访问：http://' + ip + ':' + PORT);
  if (DEFAULT_DEVICE) lines.push('  默认设备：  ' + DEFAULT_DEVICE);
  lines.push(
    '  设备地址：  在页面顶部填时钟的局域网 IP（由本服务转发，浏览器不直连设备）',
    '  目标限制：  ' + (ALLOW_ANY_HOST ? '允许任意 http 主机' : '仅本机 / 私网 / .local'),
    '  停止服务：  Ctrl+C',
    ''
  );
  console.log(lines.join('\n'));
});
