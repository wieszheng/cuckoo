/* ============================================================
   ESP32 WiFi 配网 - 交互逻辑（原生 JS，零依赖）
   支持两种模式：
   - 模拟模式（CONFIG.useMock = true）：无后端即可预览演示
   - 真实模式（CONFIG.useMock = false）：对接 ESP32 后端接口
     GET  /api/scan      -> 扫描结果 [{ssid, rssi, enc}]
     POST /api/config    -> 提交 {ssid, password}
     GET  /api/status    -> {status: online|connecting|connected|failed, message?, ip?}
   ============================================================ */
(function () {
  'use strict';

  /* ---------- 配置 ---------- */
  const CONFIG = {
    useMock: true,      // true=模拟数据；false=请求真实 ESP32 后端
    apiBase: '',        // 真实后端地址，例如 'http://192.168.4.1'
    endpoints: { scan: '/api/scan', connect: '/api/config', status: '/api/status' },
    pollTimes: 12,      // 真实模式下轮询状态的最大次数
    pollInterval: 900,  // 轮询间隔(ms)
  };

  /* ---------- 工具 ---------- */
  const $ = (s, r) => (r || document).querySelector(s);
  const $$ = (s, r) => Array.from((r || document).querySelectorAll(s));
  const sleep = (ms) => new Promise((res) => setTimeout(res, ms));
  const esc = (s) => String(s == null ? '' : s).replace(/[&<>"']/g, (c) => (
    { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]
  ));

  /* ---------- 模拟数据 ---------- */
  const MOCK_POOL = [
    { ssid: '小米路由器_5G',  rssi: -48, enc: 3 },
    { ssid: 'ChinaNet-8F2A',  rssi: -61, enc: 3 },
    { ssid: 'TP-LINK_2A1B',   rssi: -57, enc: 2 },
    { ssid: 'Home-WiFi',      rssi: -44, enc: 3 },
    { ssid: 'CMCC-gHkW',      rssi: -79, enc: 3 },
    { ssid: 'Roommate_P40',   rssi: -72, enc: 4 },
    { ssid: 'Xiaomi_Phone_5205', rssi: -86, enc: 7 },
    { ssid: 'Office_2.4G',    rssi: -66, enc: 3 },
    { ssid: 'Cafe_Free_WiFi', rssi: -51, enc: 0 },
  ];
  const ENC_NAMES = {
    0: '开放网络', 1: 'WEP', 2: 'WPA', 3: 'WPA2', 4: 'WPA/WPA2',
    5: 'WPA2 企业', 6: 'WPA3', 7: 'WPA2/WPA3', 8: 'WAPI',
  };
  const STAGE_DESC = [
    '正在将配置写入设备…',
    '正在连接路由器，请稍候…',
    '正在验证网络连接…',
  ];

  /* ---------- 图标模板 ---------- */
  const SVG_WIFI = (bars) =>
    `<svg viewBox="0 0 24 24" fill="none"><path class="b1" d="M12 19.6h.01"/><path class="b2" d="M7.3 16a6.5 6.5 0 0 1 9.4 0"/><path class="b3" d="M4.6 12.5a11 11 0 0 1 14.8 0"/><path class="b4" d="M2 9a15.5 15.5 0 0 1 20 0"/></svg>`;
  const SVG_LOCK =
    `<svg viewBox="0 0 24 24" fill="none"><rect x="4.5" y="11" width="15" height="9.5" rx="2.5" stroke="currentColor" stroke-width="2"/><path d="M8 11V8a4 4 0 0 1 8 0v3" stroke="currentColor" stroke-width="2"/></svg>`;
  const SVG_ARROW =
    `<svg viewBox="0 0 24 24" fill="none"><path d="M9 6l6 6-6 6" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/></svg>`;

  /* ---------- 状态 ---------- */
  const state = {
    networks: [],
    selected: null,
    autoScanned: false,
  };

  /* ---------- API 封装 ---------- */
  async function apiCall(action, body) {
    if (CONFIG.useMock) return mockApi(action, body);
    const url = CONFIG.apiBase + CONFIG.endpoints[action];
    const opt = body
      ? { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) }
      : {};
    const res = await fetch(url, opt);
    if (!res.ok) throw new Error('设备响应异常（HTTP ' + res.status + '）');
    return res.json();
  }

  function mockApi(action, body) {
    return new Promise((resolve, reject) => {
      setTimeout(() => {
        if (action === 'scan') {
          const list = MOCK_POOL.map((n) => ({
            ssid: n.ssid,
            rssi: Math.max(-96, Math.min(-30, n.rssi + Math.round(Math.random() * 10 - 5))),
            enc: n.enc,
          }));
          resolve(list);
        } else if (action === 'connect') {
          const pwd = (body && body.password) || '';
          if (pwd.length < 8) return reject(new Error('密码错误或网络拒绝接入，请检查后重试'));
          resolve({ ok: true });
        } else if (action === 'status') {
          resolve({ status: 'online', ip: '192.168.4.1' });
        }
      }, 650);
    });
  }

  /* ---------- 视图切换 ---------- */
  const VIEW_STEP = {
    'view-welcome': 1,
    'view-scan': 2,
    'view-password': 3,
    'view-connecting': 3,
    'view-done': 4,
  };

  function showView(id) {
    $$('.view').forEach((v) => v.classList.remove('active'));
    const el = document.getElementById(id);
    if (el) el.classList.add('active');
    updateSteps(VIEW_STEP[id] || 1);
    window.scrollTo({ top: 0, behavior: 'smooth' });
  }

  function updateSteps(current) {
    $$('#stepsBar .step').forEach((el) => {
      const s = parseInt(el.dataset.step, 10);
      el.classList.toggle('active', s === current);
      el.classList.toggle('done', s < current);
    });
  }

  /* ---------- 设备在线检测 ---------- */
  async function checkDevice() {
    const dot = $('#devStatusDot');
    const txt = $('#devStatusText');
    dot.className = 'status-dot checking';
    txt.textContent = '检测设备中…';
    try {
      const r = await apiCall('status');
      if (r && r.status) {
        dot.className = 'status-dot online';
        txt.textContent = '设备已连接';
      } else {
        throw new Error('no status');
      }
    } catch (e) {
      dot.className = 'status-dot offline';
      txt.textContent = '未检测到设备';
    }
  }

  /* ---------- WiFi 扫描 ---------- */
  async function scanWifi() {
    const btn = $('#btnScan');
    const radar = $('#radar');
    btn.disabled = true;
    radar.classList.add('scanning');
    showScanProgress(true);

    let progress = 0;
    const timer = setInterval(() => {
      progress = Math.min(92, progress + Math.random() * 18);
      $('#scanBarFill').style.width = progress + '%';
      $('#scanProgressText').textContent =
        '正在扫描附近网络… ' + (progress >= 90 ? '即将完成' : '');
    }, 140);

    try {
      const list = await apiCall('scan');
      state.networks = list
        .filter((n) => n && n.ssid)
        .sort((a, b) => b.rssi - a.rssi);
      renderNetworkList();
      $('#scanTime').textContent = '发现 ' + state.networks.length + ' 个网络 · ' + new Date().toLocaleTimeString('zh-CN', { hour12: false });
    } catch (e) {
      $('#scanTime').textContent = '扫描失败，请点击刷新重试';
      $('#scanEmpty').hidden = false;
    } finally {
      clearInterval(timer);
      $('#scanBarFill').style.width = '100%';
      await sleep(260);
      showScanProgress(false);
      $('#scanBarFill').style.width = '0';
      radar.classList.remove('scanning');
      btn.disabled = false;
    }
  }

  function showScanProgress(show) {
    $('#scanProgress').hidden = !show;
    $('#scanEmpty').hidden = true;
  }

  function renderNetworkList() {
    const list = $('#wifiList');
    const empty = $('#scanEmpty');
    empty.hidden = state.networks.length > 0;
    list.innerHTML = state.networks.map((n, i) => {
      const open = n.enc === 0;
      const bars = rssiToBars(n.rssi);
      return `
        <button class="wifi-item" data-idx="${i}" type="button">
          <span class="net-wifi bars-${bars}">${SVG_WIFI(bars)}</span>
          <span class="net-body">
            <span class="net-ssid">${esc(n.ssid)}</span>
            <span class="net-meta">${encName(n.enc)} · ${rssiLabel(n.rssi)}</span>
          </span>
          <span class="net-side">
            ${open
              ? '<span class="net-open-badge">开放</span>'
              : `<span class="net-lock">${SVG_LOCK}</span>`}
            <span class="net-arrow">${SVG_ARROW}</span>
          </span>
        </button>`;
    }).join('');
  }

  /* ---------- 选择网络 -> 密码页 ---------- */
  function selectNetwork(idx) {
    const n = state.networks[idx];
    if (!n) return;
    state.selected = n;
    $('#selSsid').textContent = n.ssid;
    $('#selMeta').textContent = encName(n.enc) + ' · ' + rssiLabel(n.rssi);
    $('#netSignal').className = 'net-wifi bars-' + rssiToBars(n.rssi);
    const lock = $('#lockBadge');
    if (n.enc === 0) {
      lock.innerHTML = '<span class="tip-dot"></span> 开放网络';
      lock.style.color = 'var(--ok)';
      lock.style.borderColor = 'rgba(46,230,166,.3)';
      lock.style.background = 'rgba(46,230,166,.09)';
    } else {
      lock.innerHTML = `<svg viewBox="0 0 24 24" fill="none"><rect x="4.5" y="11" width="15" height="9.5" rx="2.5" stroke="currentColor" stroke-width="2"/><path d="M8 11V8a4 4 0 0 1 8 0v3" stroke="currentColor" stroke-width="2"/></svg> 已加密`;
      lock.style.color = '';
      lock.style.borderColor = '';
      lock.style.background = '';
    }
    $('#passwordInput').value = '';
    $('#pwdError').hidden = true;
    $('#passwordInput').type = 'password';
    $('#btnTogglePwd').querySelector('.eye-open').hidden = false;
    $('#btnTogglePwd').querySelector('.eye-close').hidden = true;
    showView('view-password');
    setTimeout(() => $('#passwordInput').focus(), 260);
  }

  /* ---------- 连接流程 ---------- */
  function resetConnUI() {
    $('#spinnerWrap').hidden = false;
    $('#failIcon').hidden = true;
    $('#connFail').hidden = true;
    $('#connTitle').textContent = '正在连接…';
    $('#connSteps .conn-step').forEach((el) => el.classList.remove('done', 'active'));
    $('#progressFill').style.width = '0';
  }

  function setStage(idx) {
    $$('#connSteps .conn-step').forEach((el) => {
      const s = parseInt(el.dataset.stage, 10);
      el.classList.toggle('done', s < idx);
      el.classList.toggle('active', s === idx);
    });
    $('#progressFill').style.width = Math.round(((idx + 1) / 3) * 100) + '%';
    $('#connDesc').textContent = STAGE_DESC[idx] || '';
  }

  async function startConnect() {
    const n = state.selected;
    if (!n) { showView('view-scan'); return; }
    const pwd = n.enc === 0 ? '' : $('#passwordInput').value;
    $('#pwdError').hidden = true;
    if (n.enc > 0 && pwd.length < 8) {
      $('#pwdError').textContent = '密码长度不足 8 位，请重新输入';
      $('#pwdError').hidden = false;
      $('#passwordInput').focus();
      return;
    }
    $('#btnConnect').disabled = true;
    showView('view-connecting');
    resetConnUI();

    try {
      setStage(0);
      await sleep(550);

      if (CONFIG.useMock) {
        const res = await apiCall('connect', { ssid: n.ssid, password: pwd });
        if (!res.ok) throw new Error('设备拒绝配置，请重试');
        setStage(1);
        await sleep(1100);
        setStage(2);
        await sleep(900);
      } else {
        setStage(1);
        await apiCall('connect', { ssid: n.ssid, password: pwd });
        let connected = false;
        for (let i = 0; i < CONFIG.pollTimes; i++) {
          await sleep(CONFIG.pollInterval);
          const st = await apiCall('status');
          if (st.status === 'connected') { connected = true; break; }
          if (st.status === 'failed') throw new Error(st.message || '设备连接路由器失败，请检查密码');
        }
        if (!connected) throw new Error('连接超时，请检查网络信号后重试');
        setStage(2);
        await sleep(600);
      }

      setStage(3);
      $('#connTitle').textContent = '连接成功！';
      await sleep(500);
      showDone();
    } catch (e) {
      $('#spinnerWrap').hidden = true;
      $('#failIcon').hidden = false;
      $('#connTitle').textContent = '连接失败';
      $('#connDesc').textContent = '';
      $('#connFailMsg').textContent = e.message || '连接失败，请重试';
      $('#connFail').hidden = false;
    } finally {
      $('#btnConnect').disabled = false;
    }
  }

  function showConnFail(msg) {
    $('#connFailMsg').textContent = msg;
    $('#connFail').hidden = false;
  }

  function showDone() {
    const ssid = state.selected ? state.selected.ssid : '';
    $('#doneSsid').textContent = ssid;
    $('#doneSsid2').textContent = ssid;
    showView('view-done');
  }

  /* ---------- Toast 轻提示 ---------- */
  function toast(msg) {
    let el = $('#toast');
    if (!el) {
      el = document.createElement('div');
      el.id = 'toast';
      el.className = 'toast';
      document.body.appendChild(el);
    }
    el.textContent = msg;
    el.classList.add('show');
    clearTimeout(el._t);
    el._t = setTimeout(() => el.classList.remove('show'), 2600);
  }

  /* ---------- 工具函数 ---------- */
  function rssiToBars(rssi) {
    if (rssi >= -60) return 4;
    if (rssi >= -70) return 3;
    if (rssi >= -82) return 2;
    return 1;
  }
  function rssiLabel(rssi) {
    if (rssi >= -55) return '信号极佳';
    if (rssi >= -65) return '信号良好';
    if (rssi >= -75) return '信号一般';
    if (rssi >= -85) return '信号较弱';
    return '信号很弱';
  }
  function encName(e) { return ENC_NAMES[e] || '未知'; }

  /* ---------- 事件绑定 ---------- */
  function bindEvents() {
    // 欢迎页
    $('#btnStart').addEventListener('click', () => {
      showView('view-scan');
      if (!state.autoScanned) {
        state.autoScanned = true;
        scanWifi();
      }
    });

    // 扫描页
    $('#btnScan').addEventListener('click', scanWifi);
    $('#wifiList').addEventListener('click', (e) => {
      const item = e.target.closest('.wifi-item');
      if (item) selectNetwork(parseInt(item.dataset.idx, 10));
    });

    // 手动输入网络
    $('#btnManual').addEventListener('click', () => {
      const f = $('#manualForm');
      f.hidden = !f.hidden;
      if (!f.hidden) $('#manualSsid').focus();
    });
    $('#btnManualNext').addEventListener('click', () => {
      const ssid = $('#manualSsid').value.trim();
      if (!ssid) { toast('请输入网络名称'); return; }
      state.networks = [{ ssid: ssid, rssi: 0, enc: 3 }];
      $('#manualForm').hidden = true;
      $('#manualSsid').value = '';
      selectNetwork(0);
    });
    $('#manualSsid').addEventListener('keydown', (e) => {
      if (e.key === 'Enter') $('#btnManualNext').click();
    });

    // 密码页
    $('#btnBackScan').addEventListener('click', () => showView('view-scan'));
    $('#btnTogglePwd').addEventListener('click', () => {
      const input = $('#passwordInput');
      const open = $('#btnTogglePwd').querySelector('.eye-open');
      const close = $('#btnTogglePwd').querySelector('.eye-close');
      const show = input.type === 'password';
      input.type = show ? 'text' : 'password';
      open.hidden = show;
      close.hidden = !show;
      input.focus();
    });
    $('#btnConnect').addEventListener('click', startConnect);
    $('#passwordInput').addEventListener('keydown', (e) => {
      if (e.key === 'Enter') startConnect();
    });
    $('#passwordInput').addEventListener('input', () => { $('#pwdError').hidden = true; });

    // 连接页
    $('#btnRetry').addEventListener('click', startConnect);
    $('#btnBackPwd').addEventListener('click', () => showView('view-password'));

    // 完成页
    $('#btnFinish').addEventListener('click', () => {
      toast('设备已就绪，可以关闭此页面');
      $('#btnFinish').disabled = true;
      setTimeout(() => { $('#btnFinish').disabled = false; }, 2500);
    });
    $('#btnReprovision').addEventListener('click', () => {
      state.autoScanned = false;
      showView('view-scan');
      scanWifi();
    });

    // 底部重置
    $('#btnReset').addEventListener('click', () => {
      state.selected = null;
      state.autoScanned = false;
      showView('view-welcome');
    });
  }

  /* ---------- 初始化 ---------- */
  function init() {
    bindEvents();
    updateSteps(1);
    checkDevice();
    // 每 20s 静默刷新一次设备状态
    setInterval(checkDevice, 20000);
  }

  document.addEventListener('DOMContentLoaded', init);
})();
