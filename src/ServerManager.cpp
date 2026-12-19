#include "ServerManager.h"
#include "Globals.h"
#include "DisplayManager.h"
#include "NotificationManager.h"
#include "SettingsStore.h"
#include "RouteTable.h"
#include "render/Transitions.h"
#include <WebServer.h>
#include <esp-webserver.h>
#include <WiFi.h>
#include <ArduinoJson.h>
#include <Update.h>
#include <uri/UriBraces.h>
#include "icons/IconData.h"
#include "icons/NciIcon.h"
#include "IconStore.h"
#include "apps/WeatherApp.h"
#include "apps/WindApp.h"

#include <cstring>

// 派生 WebServer 只为拿到 protected 的 _currentClient（awtrix-ng 同款做法）。
// framework 收 raw body 用 client.readBytes(1436)，凑不满缓冲区时会等满 Stream
// 超时：默认 1000ms，且 send() 会把它改成 HTTP_MAX_SEND_WAIT(5000)，keep-alive
// 复用连接时下一次上传可能白等 5 秒。上传窗口内压到 120ms，结束后恢复。
// 注意必须用 Stream::setTimeout 限定名——WiFiClient 覆写的 setTimeout 单位是"秒"。
class RawWebServer : public WebServer
{
public:
    using WebServer::WebServer;
    void setRawReadTimeout(unsigned long ms) { _currentClient.Stream::setTimeout(ms); }
};

constexpr unsigned long ICON_RAW_READ_TIMEOUT_MS = 120;

RawWebServer server(80);

ESPWebServer ews(server);

// GET /ui/notify —— 通知推送卡片（内嵌，无外部依赖）。
// 页面本身不含凭据：开了 API 鉴权时在页内填一次 token（存 localStorage），
// 之后所有 API 调用由 JS 带 X-Auth-Token 完成。
static const char NOTIFY_UI_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="zh"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>NeoClock 通知</title>
<style>
:root{--bg:#12141a;--card:#1c2029;--line:#2a2f3a;--fg:#e8eaf0;--dim:#8a92a5;--acc:#3b82f6}
*{box-sizing:border-box;margin:0}
body{background:var(--bg);color:var(--fg);font:14px/1.5 system-ui,-apple-system,"Segoe UI",sans-serif;padding:16px;max-width:520px;margin:0 auto}
h1{font-size:18px;margin-bottom:12px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px;margin-bottom:14px}
label{display:block;color:var(--dim);font-size:12px;margin:8px 0 3px}
input,textarea,select{width:100%;background:#12151c;border:1px solid var(--line);border-radius:6px;color:var(--fg);padding:7px 9px;font:inherit}
textarea{resize:vertical;min-height:44px}
.row{display:flex;gap:10px}.row>div{flex:1}
input[type=color]{height:36px;padding:2px}
input[type=checkbox]{width:auto;vertical-align:-2px}
.btn{background:var(--acc);border:0;border-radius:6px;color:#fff;padding:9px 14px;font:inherit;cursor:pointer;margin-top:10px}
.btn.sec{background:#2a2f3a}
.msg{font-size:12px;min-height:16px;margin-top:8px}
.msg.err{color:#f87171}.msg.ok{color:#4ade80}
h2{font-size:13px;color:var(--dim);margin-bottom:8px}
.item{border:1px solid var(--line);border-radius:8px;padding:8px 10px;margin-bottom:8px;display:flex;justify-content:space-between;gap:8px;align-items:center}
.item .t{overflow:hidden;text-overflow:ellipsis}
.item .meta{color:var(--dim);font-size:11px}
.item button{background:none;border:1px solid var(--line);border-radius:5px;color:var(--dim);cursor:pointer;padding:3px 8px;font-size:12px;white-space:nowrap}
.hold{color:#fbbf24}.hi{color:#f87171}
</style></head><body>
<h1>NeoClock 通知推送</h1>
<div class="card">
<label>API Token（设备未开鉴权可留空，只保存在本浏览器）</label>
<input id="token" type="password" placeholder="X-Auth-Token" autocomplete="off">
</div>
<div class="card">
<h2>发送通知</h2>
<label>文本（1..160）</label>
<textarea id="text" maxlength="160" placeholder="要显示的文字"></textarea>
<div class="row"><div>
<label>名称（去重用，可空）</label><input id="name" placeholder="如 weather-alert">
</div><div>
<label>颜色</label><input id="color" type="color" value="#ffffff">
</div></div>
<div class="row"><div>
<label>时长 ms（0=播一遍滚动）</label><input id="durationMs" type="number" value="5000" min="0" step="500">
</div><div>
<label>排队过期 ttlMs（0=不过期）</label><input id="ttlMs" type="number" value="0" min="0" step="1000">
</div></div>
<div class="row" style="margin-top:10px">
<div><label style="display:inline"><input id="hold" type="checkbox"> hold 常驻</label></div>
<div><label style="display:inline"><input id="high" type="checkbox"> 高优先级</label></div>
</div>
<button class="btn" onclick="send()">发送</button>
<div id="sendMsg" class="msg"></div>
</div>
<div class="card">
<h2>当前状态 <button class="btn sec" style="padding:3px 10px;margin:0" onclick="load()">刷新</button></h2>
<div id="status">…</div>
</div>
<script>
const T=document.getElementById('token');
T.value=localStorage.getItem('nc_token')||'';
T.onchange=()=>localStorage.setItem('nc_token',T.value);
const hdr=()=>({'Content-Type':'application/json','X-Auth-Token':T.value});
function esc(s){return (s||'').replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
async function send(){
 const m=document.getElementById('sendMsg');m.className='msg';m.textContent='';
 const body={text:document.getElementById('text').value,
  durationMs:+document.getElementById('durationMs').value||0,
  textColor:document.getElementById('color').value,
  hold:document.getElementById('hold').checked,
  priority:document.getElementById('high').checked?'high':'normal'};
 const n=document.getElementById('name').value.trim();if(n)body.name=n;
 const ttl=+document.getElementById('ttlMs').value||0;if(ttl)body.ttlMs=ttl;
 try{
  const r=await fetch('/api/v1/notifications',{method:'POST',headers:hdr(),body:JSON.stringify(body)});
  const j=await r.json();
  if(!r.ok){m.className='msg err';m.textContent=(j.error&&(j.error.message||j.error.code))||r.status;return}
  m.className='msg ok';m.textContent='已受理（队列 '+j.queuedCount+' 条待播）';load();
 }catch(e){m.className='msg err';m.textContent=e.message}
}
function itemHtml(e,extra){
 const tags=(e.hold?'<span class="hold">hold</span> ':'')+(e.priority==='high'?'<span class="hi">high</span> ':'');
 return '<div class="item"><div class="t">'+tags+esc(e.text)
  +'<div class="meta">'+esc(e.name||'(无名)')+' · '+e.durationMs+'ms'+(e.ttlMs?' · ttl '+e.ttlMs:'')+(e.ageMs!=null?' · 已等 '+Math.round(e.ageMs/1000)+'s':'')+'</div></div>'
  +extra+'</div>';
}
async function load(){
 const s=document.getElementById('status');
 try{
  const r=await fetch('/api/v1/notifications',{headers:hdr()});
  const j=await r.json();
  if(!r.ok){s.innerHTML='<div class="msg err">'+(j.error&&j.error.message||r.status)+'</div>';return}
  let h='';
  if(j.active)h+=itemHtml(j,'<button onclick="delActive()">关闭</button>');
  else h+='<div class="meta" style="color:var(--dim);margin-bottom:8px">没有在播的通知</div>';
  for(const q of j.queue)h+=itemHtml(q,q.name?'<button onclick="delQueued(\''+encodeURIComponent(q.name)+'\')">移除</button>':'');
  if(j.queuedCount)h+='<button class="btn sec" style="padding:5px 10px" onclick="delQueue()">清空队列</button>';
  s.innerHTML=h;
 }catch(e){s.innerHTML='<div class="msg err">'+e.message+'</div>'}
}
async function delActive(){await fetch('/api/v1/notifications/active',{method:'DELETE',headers:hdr()});load()}
async function delQueue(){await fetch('/api/v1/notifications/queue',{method:'DELETE',headers:hdr()});load()}
async function delQueued(n){await fetch('/api/v1/notifications/queue?name='+n,{method:'DELETE',headers:hdr()});load()}
load();setInterval(load,2000);
</script></body></html>)rawliteral";

// GET /update —— OTA 固件升级页（内嵌，无外部依赖）。POST /update 收固件流。
// 页面不含凭据：开了 API 鉴权时在页内填一次 token（存 localStorage）。
static const char OTA_UI_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="zh"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>NeoClock OTA</title>
<style>
:root{--bg:#12141a;--card:#1c2029;--line:#2a2f3a;--fg:#e8eaf0;--dim:#8a92a5;--acc:#3b82f6}
*{box-sizing:border-box;margin:0}
body{background:var(--bg);color:var(--fg);font:14px/1.5 system-ui,sans-serif;padding:16px;max-width:520px;margin:0 auto}
h1{font-size:18px;margin-bottom:12px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px;margin-bottom:14px}
label{display:block;color:var(--dim);font-size:12px;margin:8px 0 3px}
input{width:100%;background:#12151c;border:1px solid var(--line);border-radius:6px;color:var(--fg);padding:7px 9px;font:inherit}
.btn{background:var(--acc);border:0;border-radius:6px;color:#fff;padding:9px 14px;font:inherit;cursor:pointer;margin-top:10px}
.btn:disabled{opacity:.5;cursor:default}
.bar{height:10px;background:#12151c;border:1px solid var(--line);border-radius:5px;margin-top:12px;overflow:hidden}
.bar i{display:block;height:100%;width:0;background:var(--acc);transition:width .15s}
.msg{font-size:12px;min-height:16px;margin-top:8px}
.msg.err{color:#f87171}.msg.ok{color:#4ade80}
.warn{color:#fbbf24;font-size:12px}
</style></head><body>
<h1>NeoClock OTA 固件升级</h1>
<div class="card">
<label>API Token（设备未开鉴权可留空，只保存在本浏览器）</label>
<input id="token" type="password" placeholder="X-Auth-Token" autocomplete="off">
</div>
<div class="card">
<label>固件文件（PlatformIO 产物 .pio/build/esp32dev/firmware.bin）</label>
<input id="file" type="file" accept=".bin">
<div class="bar"><i id="bar"></i></div>
<button class="btn" id="go" onclick="upload()">开始升级</button>
<div id="msg" class="msg"></div>
<p class="warn">上传期间点阵屏显示进度条；完成后设备自动重启。图标等 LittleFS 内容不受影响。</p>
</div>
<script>
const T=document.getElementById('token');
T.value=localStorage.getItem('nc_token')||'';
T.onchange=()=>localStorage.setItem('nc_token',T.value);
function upload(){
 const f=document.getElementById('file').files[0];
 const m=document.getElementById('msg'),bar=document.getElementById('bar'),go=document.getElementById('go');
 m.className='msg';m.textContent='';
 if(!f){m.className='msg err';m.textContent='先选择 firmware.bin';return}
 go.disabled=true;m.textContent='上传中… 请勿断电';
 const fd=new FormData();fd.append('firmware',f,f.name);
 const x=new XMLHttpRequest();
 x.open('POST','/update');
 x.setRequestHeader('X-Auth-Token',T.value);
 x.upload.onprogress=e=>{if(e.lengthComputable)bar.style.width=Math.round(e.loaded/e.total*100)+'%'};
 x.onload=()=>{try{const j=JSON.parse(x.responseText);
   if(x.status===200&&j.ok){bar.style.width='100%';m.className='msg ok';m.textContent='升级成功，设备重启中…';}
   else{m.className='msg err';m.textContent=(j.error&&(j.error.message||j.error.code))||('HTTP '+x.status);go.disabled=false;}
  }catch(e){m.className='msg err';m.textContent='HTTP '+x.status;go.disabled=false;}};
 x.onerror=()=>{m.className='msg err';m.textContent='网络错误';go.disabled=false;};
 x.send(fd);
}
</script></body></html>)rawliteral";

namespace
{
// ---- API 访问控制 ----
bool apiAuthEnabled = false;
String apiToken;

constexpr const char *AUTH_HEADER = "X-Auth-Token";
constexpr size_t API_TOKEN_MIN = 8;
constexpr size_t API_TOKEN_MAX = 32;

// 改凭据已改为「保存即重启」：运行时不再产生 Connecting/Success 状态。
// 这个回调现在只剩参数校验失败（ssid_required）的屏幕提示：显示 FAIL/NO SSID，
// 停留一段时间后 updateConnectState() 回到 Idle，切回 SETUP。
void handleWifiConnectState(ESPWebServerConnectState state, const char *message)
{
    DisplayManager.setProvisioningMessage(message ? message : "");
    switch (state)
    {
    case ESPWebServerConnectState::Failed:
        DisplayManager.setProvisioningStatus(ProvisioningDisplayStatus::Failed);
        break;
    case ESPWebServerConnectState::Idle:
    case ESPWebServerConnectState::Connecting:
    case ESPWebServerConnectState::Success:
    default:
        DisplayManager.setProvisioningStatus(ProvisioningDisplayStatus::Waiting);
        break;
    }
}

void sendJson(int status, const String &body)
{
    server.send(status, "application/json", body);
}

// 统一错误体：所有 API 失败都走这里，前端只写一套解析
void sendError(int status, const char *code, const String &message, const char *field = nullptr)
{
    String body = "{\"error\":{\"code\":\"";
    body += code;
    body += "\",\"message\":\"";
    body += message;
    if (field)
    {
        body += "\",\"field\":\"";
        body += field;
    }
    body += "\"}}";
    sendJson(status, body);
}

bool authOk()
{
    if (!apiAuthEnabled)
        return true;

    // 优先 header（curl / fetch 都能设），query 便于浏览器直接点链接调试
    String supplied = server.header(AUTH_HEADER);
    if (!supplied.length())
        supplied = server.arg("token");

    if (supplied.length() && supplied == apiToken)
        return true;

    sendError(401, "unauthorized", "missing or invalid X-Auth-Token");
    return false;
}

// 给所有 API handler 套一层鉴权，避免每个函数重复写 if
WebServer::THandlerFunction requireAuth(WebServer::THandlerFunction fn)
{
    return [fn]()
    {
        if (authOk())
            fn();
    };
}

String systemJson()
{
    String body = "{\"apiAuthEnabled\":";
    body += apiAuthEnabled ? "true" : "false";
    body += ",\"apiTokenSet\":";
    body += apiToken.length() ? "true" : "false";
    body += ",\"authHeader\":\"";
    body += AUTH_HEADER;
    body += "\"}";
    return body;
}

// 流式上传状态：不再把整段 body 攒在 RAM 里，边收边写临时文件
struct IconUpload
{
    String name;
    size_t length = 0;
    bool rejected = false;   // 鉴权失败/超限：后续块全部丢弃，不写盘
    bool failed = false;     // 写盘出错
    File file;
};

IconUpload iconUpload;

void handleVersion()
{
    String body = "{\"version\":\"";
    body += VERSION;
    body += "\"}";
    sendJson(200, body);
}

void handleCapabilities()
{
    String body = "{\"version\":\"";
    body += VERSION;
    body += "\",\"width\":";
    body += DisplayManager.width();
    body += ",\"height\":";
    body += DisplayManager.height();
    body += ",\"icons\":{\"maxBytes\":";
    body += NciIcon::MAX_BYTES;
    body += ",\"maxNameLength\":31";
    body += ",\"formats\":[\"nci2-rgb565\",\"nci2-rgb565-vartime\"]}";
    body += ",\"transitions\":[";
    for (uint8_t i = 0; i < kTransitionIdCount; ++i)
    {
        if (i)
            body += ',';
        body += '"';
        body += kTransitionNames[i];
        body += '"';
    }
    // 实时预览能力声明：App 据此决定是否启用条件请求与 layer 参数。
    // maxPollMs 是建议的最快探测间隔（静态画面应退避到 250ms）。
    body += "],\"preview\":{\"layers\":[\"output\",\"content\"],\"formats\":[\"json\"],\"conditional\":true,\"maxPollMs\":100}";
    body += ",\"auth\":";
    body += systemJson();
    body += "}";
    sendJson(200, body);
}

void handleSystemGet()
{
    sendJson(200, systemJson());
}

void handleSystemPut()
{
    StaticJsonDocument<256> doc;
    if (deserializeJson(doc, server.arg("plain")))
    {
        sendError(400, "invalidJson", "request body must be a JSON object");
        return;
    }

    SecuritySettings security = SettingsStore.loadSecurity();
    bool changed = false;

    if (doc.containsKey("apiToken"))
    {
        String token = doc["apiToken"].as<String>();
        if (token.length() < API_TOKEN_MIN || token.length() > API_TOKEN_MAX)
        {
            sendError(400, "validationFailed", "apiToken must be 8..32 characters", "apiToken");
            return;
        }
        security.apiToken = token;
        changed = true;
    }

    if (doc.containsKey("apiAuthEnabled"))
    {
        const bool enable = doc["apiAuthEnabled"].as<bool>();
        if (enable && security.apiToken.length() < API_TOKEN_MIN)
        {
            sendError(400, "validationFailed", "set apiToken before enabling auth", "apiAuthEnabled");
            return;
        }
        security.apiAuthEnabled = enable;
        changed = true;
    }

    if (!changed)
    {
        sendError(400, "validationFailed", "nothing to update");
        return;
    }

    SettingsStore.saveSecurity(security);
    apiToken = security.apiToken;
    apiAuthEnabled = security.apiAuthEnabled && apiToken.length() >= API_TOKEN_MIN;
    sendJson(200, systemJson());
}

void handleDevice()
{
    String body = "{\"id\":\"";
    body += HOSTNAME;
    body += "\",\"hostname\":\"";
    body += HOSTNAME;
    body += "\",\"ip\":\"";
    body += WiFi.localIP().toString();
    body += "\",\"apIp\":\"";
    body += WiFi.softAPIP().toString();
    body += "\",\"wifiConnected\":";
    body += WiFi.status() == WL_CONNECTED ? "true" : "false";
    body += ",\"rssi\":";
    body += WiFi.status() == WL_CONNECTED ? String(WiFi.RSSI()) : String(0);
    body += ",\"uptimeMs\":";
    body += millis();
    body += ",\"freeHeap\":";
    body += ESP.getFreeHeap();
    body += ",\"ntpTz\":\"";
    body += NTP_TZ;
    body += "\",\"ntpServer\":\"";
    body += NTP_SERVER;
    body += "\"}";
    sendJson(200, body);
}

void handleDisplayGet()
{
    sendJson(200, DisplayManager.getDisplayJson());
}

void handleDisplayPatch()
{
    String error;
    if (!DisplayManager.patchDisplay(server.arg("plain"), error))
    {
        sendError(400, "validationFailed", error);
        return;
    }
    sendJson(200, DisplayManager.getDisplayJson());
}

// 跨域预检统一出口。ESP32 WebServer 不做 OPTIONS 分发，未注册的 OPTIONS 会落到 404，
// 浏览器预检一失败，后面的 PATCH/PUT/DELETE 全被拦掉。这里用 onNotFound 兜住所有路径，
// 新增 API 不必再补一条 HTTP_OPTIONS 注册。
// 注意：Allow-Origin / Allow-Methods / Allow-Headers 已由 server.enableCORS(true) 统一附加，
// 这里只补它不管的两项，避免出现重复的 CORS 头（重复会被浏览器判为非法）。
void handlePreflight()
{
    // Chrome 从公网页面访问局域网设备时会带这个请求头，回应后才会放行
    if (server.hasHeader("Access-Control-Request-Private-Network"))
        server.sendHeader("Access-Control-Allow-Private-Network", "true");
    // 缓存预检结果：10 分钟内同一 origin+方法+头组合不再重复发 OPTIONS
    server.sendHeader("Access-Control-Max-Age", "600");
    server.send(204);
}

void handleUnmatched()
{
    if (server.method() == HTTP_OPTIONS)
    {
        handlePreflight();
        return;
    }
    if (server.uri().startsWith("/api/"))
    {
        sendError(404, "notFound", "unknown route");
        return;
    }
    server.send(404, "text/plain", "Not found");
}

// ETag 用双引号包住帧序号；客户端原样回传即可，弱校验 W/ 前缀也兼容。
String screenEtag(uint32_t seq)
{
    String s;
    s.reserve(16);
    s += '"';
    s += seq;
    s += '"';
    return s;
}

// If-None-Match 解析：支持 "123" / W/"123" / * / 逗号分隔多值。
// 只要有一个值等于当前帧序号就认为未变化。
bool screenEtagMatches(const String &raw, uint32_t seq)
{
    String v = raw;
    v.trim();
    if (v == "*")
        return true;
    const String expected(seq);
    int start = 0;
    while (start < static_cast<int>(v.length()))
    {
        const int comma = v.indexOf(',', start);
        String tok = comma < 0 ? v.substring(start) : v.substring(start, comma);
        tok.trim();
        if (tok.startsWith("W/"))
            tok.remove(0, 2);
        tok.replace("\"", "");
        tok.trim();
        if (tok == expected)
            return true;
        if (comma < 0)
            break;
        start = comma + 1;
    }
    return false;
}

void handleScreenGet()
{
    // 条件请求：ETag = 输出帧序号。静态画面序号不变 → 304 无 body，
    // 固件侧连 JSON 都不用拼。304 仍走 requireAuth（见 kRoutes[] 的 auth:true）。
    server.sendHeader("Cache-Control", "no-store");
    // enableCORS(true) 只加 Allow-* 三项；浏览器 fetch 要读自定义响应头，必须显式暴露
    server.sendHeader("Access-Control-Expose-Headers", "ETag, X-Frame-Seq, Cache-Control");

    const uint32_t seq = DisplayManager.screenFrameSeq();
    if (server.hasHeader("If-None-Match") &&
        screenEtagMatches(server.header("If-None-Match"), seq))
    {
        server.sendHeader("ETag", screenEtag(seq));
        server.sendHeader("X-Frame-Seq", String(seq));
        server.send(304);
        return;
    }

    // layer: output（默认，所见即所得）/ content（原始内容帧，图标布局调试）。
    // format=bin 属 P1，P0 未实现，未知值一律按 json 处理。
    const String layer = server.hasArg("layer") ? server.arg("layer") : String("output");
    uint32_t bodySeq = 0;
    String body = DisplayManager.getScreenJson(layer.c_str(), bodySeq);
    // 用 body 自带的序号发 ETag，保证响应头与快照同源：判 304 之后若又出了
    // 新帧，客户端存下的仍是这份 body 的序号，不会永远拿不到下一帧。
    server.sendHeader("ETag", screenEtag(bodySeq));
    server.sendHeader("X-Frame-Seq", String(bodySeq));
    sendJson(200, body);
}

void handleAppsGet()
{
    sendJson(200, DisplayManager.getAppsJson());
}

void handleNotificationGet()
{
    sendJson(200, NotificationManager.getJson());
}

void handleNotificationPost()
{
    String error;
    if (!NotificationManager.notify(server.arg("plain"), error))
    {
        if (error == "queueFull")
        {
            sendError(409, "queueFull", "notification queue is full (6 queued)");
            return;
        }
        sendError(400, "validationFailed", error);
        return;
    }
    sendJson(200, NotificationManager.getJson());
}

void handleNotificationDismiss()
{
    NotificationManager.dismiss();
    sendJson(200, "{\"ok\":true}");
}

// DELETE /api/v1/notifications/queue —— 清待播队列；?name=xxx 只删同名的
void handleNotificationQueueDelete()
{
    const String name = server.arg("name");
    const uint8_t removed = NotificationManager.clearQueue(name);
    String json = "{\"ok\":true,\"removed\":";
    json += removed;
    json += '}';
    sendJson(200, json);
}

// 浏览器推送卡片：纯静态页（不含凭据），API 调用由页内 JS 带 token 完成
void handleNotifyUiPage()
{
    server.send_P(200, PSTR("text/html; charset=utf-8"), NOTIFY_UI_HTML);
}

// ---- OTA 固件升级 ----
// 上传期间 loop() 被 handleClient 占住、tick 不跑：进度条由上传回调主动绘制。
// 镜像校验对齐 awtrix-ng（HttpFirmwareUpload.inc）：累积头 36 字节先做
// 魔数 / chipId / app-desc 检查，不是本机固件就在写 flash 之前拒绝。
bool otaFailed = false;
uint16_t otaFailStatus = 500; // 400 = 镜像不合法；500 = 写入/收尾失败
String otaFailMsg;
size_t otaExpectedBytes = 0; // Content-Length（multipart 总长，略大于固件，进度条够用）

constexpr uint8_t OTA_IMG_MAGIC = 0xE9;        // ESP 镜像头魔数
constexpr uint8_t OTA_FLASH_ERASED = 0xFF;     // 整片烧录镜像首字节（含 bootloader）
constexpr size_t OTA_HDR_CHIP_ID_OFF = 12;     // 镜像头 chip id（LE uint16）
constexpr uint16_t OTA_EXPECTED_CHIP = 0x0000; // ESP32（经典款）
constexpr size_t OTA_HDR_APP_DESC_OFF = 0x20;  // esp_app_desc_t 起始偏移
constexpr uint32_t OTA_APP_DESC_MAGIC = 0xABCD5432UL;
constexpr size_t OTA_HDR_CHECK_LEN = OTA_HDR_APP_DESC_OFF + 4;

uint8_t otaHeader[OTA_HDR_CHECK_LEN]; // 累积的镜像头（跨上传分块）
uint8_t otaHeaderLen = 0;
bool otaHeaderChecked = false;

void otaReject(uint16_t status, const String &msg)
{
    otaFailed = true;
    otaFailStatus = status;
    otaFailMsg = msg;
    Update.abort();
}

// 头字节攒够后校验一次；不合法返回 false（调用方停止写 flash）
bool otaCheckHeader(const uint8_t *buf, size_t len)
{
    if (otaHeaderChecked)
        return true;
    const size_t take = min(len, OTA_HDR_CHECK_LEN - static_cast<size_t>(otaHeaderLen));
    memcpy(otaHeader + otaHeaderLen, buf, take);
    otaHeaderLen += take;
    if (otaHeaderLen < OTA_HDR_CHECK_LEN)
        return true; // 还没攒够，下一块继续

    otaHeaderChecked = true;
    if (otaHeader[0] == OTA_FLASH_ERASED)
    {
        otaReject(400, "USB install image; upload the OTA firmware.bin");
        return false;
    }
    if (otaHeader[0] != OTA_IMG_MAGIC)
    {
        otaReject(400, "not a firmware image");
        return false;
    }
    const uint16_t chip = static_cast<uint16_t>(otaHeader[OTA_HDR_CHIP_ID_OFF]) |
                          static_cast<uint16_t>(otaHeader[OTA_HDR_CHIP_ID_OFF + 1] << 8);
    if (chip != OTA_EXPECTED_CHIP)
    {
        otaReject(400, "image for a different chip, device is ESP32");
        return false;
    }
    uint32_t appDesc = 0;
    memcpy(&appDesc, otaHeader + OTA_HDR_APP_DESC_OFF, sizeof(appDesc));
    if (appDesc != OTA_APP_DESC_MAGIC)
    {
        otaReject(400, "USB install image; upload the OTA firmware.bin");
        return false;
    }
    return true;
}

void handleUpdatePage()
{
    server.send_P(200, PSTR("text/html; charset=utf-8"), OTA_UI_HTML);
}

void handleUpdateResult()
{
    if (otaFailed)
    {
        sendError(otaFailStatus, otaFailStatus == 400 ? "wrongImage" : "updateFailed",
                  otaFailMsg.length() ? otaFailMsg : Update.errorString());
        return;
    }
    if (Update.hasError() || !Update.end())
    {
        sendError(500, "updateFailed", Update.errorString());
        return;
    }
    sendJson(200, "{\"ok\":true}");
    delay(500); // 让响应先出去
    ESP.restart();
}

void handleUpdateUpload()
{
    HTTPUpload &upload = server.upload();
    if (upload.status == UPLOAD_FILE_START)
    {
        if (!authOk()) // 上传回调不走 requireAuth，自己验
        {
            otaReject(401, "unauthorized");
            return;
        }
        otaFailed = false;
        otaFailStatus = 500;
        otaFailMsg = "";
        otaHeaderLen = 0;
        otaHeaderChecked = false;
        otaExpectedBytes = server.header("Content-Length").toInt();
        // 预检：连 multipart 外壳都放不进 OTA 分区的直接拒（ng 同款）
        if (otaExpectedBytes > 0 && otaExpectedBytes > ESP.getFreeSketchSpace())
        {
            otaReject(400, "image too large for the OTA partition");
            return;
        }
        DisplayManager.showOtaProgress(0);
        if (!Update.begin(UPDATE_SIZE_UNKNOWN))
            otaReject(500, Update.errorString());
    }
    else if (upload.status == UPLOAD_FILE_WRITE && !otaFailed)
    {
        // 首块校验：镜像头不合法时一个字节都不写进 flash
        if (!otaCheckHeader(upload.buf, upload.currentSize))
            return;
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize)
        {
            otaReject(500, Update.errorString());
            return;
        }
        if (otaExpectedBytes > 0)
        {
            uint32_t pct = static_cast<uint32_t>(upload.totalSize) * 100 / otaExpectedBytes;
            if (pct > 99)
                pct = 99; // 尾部是 multipart 收尾，不算固件
            DisplayManager.showOtaProgress(static_cast<uint8_t>(pct));
        }
    }
    else if (upload.status == UPLOAD_FILE_END && !otaFailed)
    {
        DisplayManager.showOtaProgress(100);
    }
    else if (upload.status == UPLOAD_FILE_ABORTED)
    {
        otaReject(500, "upload aborted");
    }
}

void handleIconsGet()
{
    String json = "{\"builtin\":";
    json += IconData::listJson();
    json += ",\"stored\":";
    json += IconStore.listJson();
    json += "}";
    sendJson(200, json);
}

String iconNameFromPath(const String &path)
{
    const String prefix = "/api/v1/icons/";
    if (!path.startsWith(prefix) || path.length() <= prefix.length())
        return "";
    return path.substring(prefix.length());
}

// 图标上传期间的渲染托管守卫。framework 的 raw body 读取会阻塞在
// client.readBytes(1436) 里（详见 DisplayManager.cpp 的 blockingRender 说明），
// 期间 loop() 不跑、pump() 也插不进帧。托管必须覆盖 RAW_START..RAW_END 全窗口：
// 即使请求被拒（鉴权失败 / 413），framework 仍会把 body 读完，照样会卡画面。
static bool iconRenderGuardActive = false;

static void beginIconRender()
{
    if (iconRenderGuardActive)
        return;
    DisplayManager.beginBlockingRender();
    iconRenderGuardActive = true;
}

static void endIconRender()
{
    if (!iconRenderGuardActive)
        return;
    iconRenderGuardActive = false;
    DisplayManager.endBlockingRender();
}

void handleIconPutRaw()
{
    HTTPRaw &raw = server.raw();

    if (raw.status == RAW_START)
    {
        server.setRawReadTimeout(ICON_RAW_READ_TIMEOUT_MS);
        beginIconRender();
        iconUpload.name = server.pathArg(0);
        if (!iconUpload.name.length())
            iconUpload.name = iconNameFromPath(server.uri());
        iconUpload.length = 0;
        iconUpload.failed = false;

        // 鉴权放在 body 之前：未授权就连流量都不用收
        iconUpload.rejected = !authOk();
        if (iconUpload.rejected)
            return;

        const int declared = server.clientContentLength();
        if (declared > static_cast<int>(NciIcon::MAX_BYTES))
        {
            sendError(413, "payloadTooLarge", "NCI file exceeds size limit");
            iconUpload.rejected = true;
            return;
        }

        // 预留一点余量：客户端声明长度可能比实际少
        iconUpload.file = IconStore.openUploadTemp();
        if (!iconUpload.file)
        {
            sendError(500, "storageError", "could not open upload file");
            iconUpload.rejected = true;
        }
        return;
    }

    if (raw.status == RAW_WRITE)
    {
        if (!iconUpload.rejected && raw.currentSize)
        {
            if (iconUpload.length + raw.currentSize > NciIcon::MAX_BYTES)
            {
                iconUpload.rejected = true;
                if (iconUpload.file)
                    iconUpload.file.close();
                IconStore.abortUpload();
                sendError(413, "payloadTooLarge", "NCI file exceeds size limit");
                return;
            }
            if (iconUpload.file.write(raw.buf, raw.currentSize) != raw.currentSize)
                iconUpload.failed = true;
            iconUpload.length += raw.currentSize;
        }
        // 托管任务创建失败时的兜底：所有权仍归 MainLoop，pump() 自动恢复逐块插帧
        DisplayManager.pump();
        return;
    }

    if (raw.status == RAW_ABORTED)
    {
        server.setRawReadTimeout(HTTP_MAX_SEND_WAIT);
        endIconRender();
        if (iconUpload.file)
            iconUpload.file.close();
        IconStore.abortUpload();
        if (!iconUpload.rejected)
            sendError(400, "uploadAborted", "icon upload aborted");
        iconUpload.rejected = true;
        return;
    }

    // RAW_END：body 已收完，先恢复 socket 超时、归还画布所有权再落盘——
    // commitUpload() 会 invalidate IconCache，不能和渲染任务里读图标的 IconPlayer 并发。
    server.setRawReadTimeout(HTTP_MAX_SEND_WAIT);
    endIconRender();
    DisplayManager.pump(); // 任务停了，pump 恢复工作，补一帧

    if (iconUpload.rejected)
        return;
    if (iconUpload.file)
        iconUpload.file.close();
    if (iconUpload.failed)
    {
        IconStore.abortUpload();
        sendError(500, "storageError", "could not write upload file");
        return;
    }

    String error;
    if (!IconStore.commitUpload(iconUpload.name, error))
    {
        sendError(400, "validationFailed", error);
        return;
    }

    String body = "{\"ok\":true,\"name\":\"";
    body += iconUpload.name;
    body += "\"}";
    sendJson(200, body);
}

void handleIconDelete()
{
    String name = server.pathArg(0);
    if (!name.length())
        name = iconNameFromPath(server.uri());
    if (!IconStore.remove(name))
    {
        sendError(404, "notFound", "icon not found");
        return;
    }
    // 删掉的图标可能正被某个 app 绑着，顺手把绑定退回默认，别让画面卡在占位文字
    DisplayManager.releaseIcon(name);
    sendJson(200, "{\"ok\":true}");
}

void handleNextApp()
{
    DisplayManager.nextApp();
    sendJson(200, DisplayManager.getAppsJson());
}

void handlePreviousApp()
{
    DisplayManager.previousApp();
    sendJson(200, DisplayManager.getAppsJson());
}

void handleActiveAppPut()
{
    StaticJsonDocument<128> doc;
    DeserializationError err = deserializeJson(doc, server.arg("plain"));
    if (err || !doc.containsKey("name"))
    {
        sendError(400, "validationFailed", "name required", "name");
        return;
    }

    String name = doc["name"].as<String>();
    const bool fast = doc["fast"] | false;   // true = 不播过渡直接硬切
    if (!DisplayManager.switchToApp(name, fast))
    {
        sendError(404, "notFound", "no such app or app is disabled", "name");
        return;
    }
    sendJson(200, DisplayManager.getAppsJson());
}

// PUT /api/v1/apps/order  body: {"order":["Time","Date"],"disabled":["Cuckoo"]}
// 双名单模型：disabled 是全量名单（必填，没提到的一律启用），
// order 可选（部分排序，未提及的按原顺序追加）。整个请求要么全成要么不动。
void handleAppOrderPut()
{
    StaticJsonDocument<512> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.is<JsonObject>())
    {
        sendError(400, "invalidJson", "request body must be a JSON object");
        return;
    }
    if (!doc.containsKey("disabled") || !doc["disabled"].is<JsonArray>())
    {
        sendError(400, "validationFailed", "disabled is required (array of app names, may be empty)", "disabled");
        return;
    }
    if (doc.containsKey("order") && !doc["order"].is<JsonArray>())
    {
        sendError(400, "validationFailed", "order must be an array of app names", "order");
        return;
    }

    // 数组转逗号分隔名单，元素必须是字符串
    String orderCsv, disabledCsv;
    if (doc.containsKey("order"))
    {
        for (JsonVariant v : doc["order"].as<JsonArray>())
        {
            if (!v.is<const char *>())
            {
                sendError(400, "validationFailed", "order entries must be strings", "order");
                return;
            }
            if (orderCsv.length())
                orderCsv += ',';
            orderCsv += v.as<const char *>();
        }
    }
    for (JsonVariant v : doc["disabled"].as<JsonArray>())
    {
        if (!v.is<const char *>())
        {
            sendError(400, "validationFailed", "disabled entries must be strings", "disabled");
            return;
        }
        if (disabledCsv.length())
            disabledCsv += ',';
        disabledCsv += v.as<const char *>();
    }

    String error;
    switch (DisplayManager.setAppOrder(orderCsv, disabledCsv, error))
    {
    case AppManageResult::Ok:
        sendJson(200, DisplayManager.getAppsJson());
        return;
    case AppManageResult::UnknownApp:
        // 错误来源可能落在 order 或 disabled 上，field 跟着走，方便前端定位到具体输入框
        sendError(400, "validationFailed", error,
                  error.startsWith("unknown app in disabled") ? "disabled" : "order");
        return;
    case AppManageResult::LastEnabled:
        sendError(400, "validationFailed", "cannot disable all apps", "disabled");
        return;
    case AppManageResult::StorageError:
    default:
        sendError(500, "storageError", "could not persist app order");
        return;
    }
}

// PUT /api/v1/apps/{name}/enabled   body: true / false（裸 JSON 布尔）
void handleAppEnabledPut()
{
    const String name = server.pathArg(0);

    StaticJsonDocument<32> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.is<bool>())
    {
        sendError(400, "validationFailed", "request body must be true or false");
        return;
    }

    switch (DisplayManager.setAppEnabled(name, doc.as<bool>()))
    {
    case AppManageResult::Ok:
        sendJson(200, DisplayManager.getAppsJson());
        return;
    case AppManageResult::NoSuchApp:
        sendError(404, "notFound", "no such app", "name");
        return;
    case AppManageResult::LastEnabled:
        sendError(400, "validationFailed", "cannot disable the last enabled app", "name");
        return;
    case AppManageResult::StorageError:
    default:
        sendError(500, "storageError", "could not persist app state");
        return;
    }
}

// GET /api/v1/apps/{name}/settings — 该 app 支持的个性化设置（颜色等，键由各 app 自己声明）
void handleAppSettingsGet()
{
    bool found = false;
    const String json = DisplayManager.getAppSettingsJson(server.pathArg(0), found);
    if (!found)
    {
        sendError(404, "notFound", "no such app", "name");
        return;
    }
    sendJson(200, json);
}

// PATCH /api/v1/apps/{name}/settings — 部分更新。键未知或值非法 → 400，且不落盘半成品。
// 颜色写法："#RRGGBB" / "RRGGBB" / [r,g,b] / 0xRRGGBB；null = 回到该 app 的出厂色。
void handleAppSettingsPatch()
{
    const String name = server.pathArg(0);
    String error;
    bool found = false;
    if (!DisplayManager.patchAppSettings(name, server.arg("plain"), error, found))
    {
        if (!found)
            sendError(404, "notFound", "no such app", "name");
        else
            sendError(400, "validationFailed", error);
        return;
    }
    sendJson(200, DisplayManager.getAppSettingsJson(name, found));
}

// PUT /api/v1/apps/{name}/duration — 单 app 显示时长覆盖（0/null = 跟随全局）
// body: {"durationMs":5000} 或裸 5000；null / 0 = 恢复继承全局
void handleAppDurationPut()
{
    const String name = server.pathArg(0);

    String body = server.arg("plain");
    body.trim();

    StaticJsonDocument<96> doc;
    if (deserializeJson(doc, body))
    {
        sendError(400, "invalidJson", "request body must be a JSON number, null or {\"durationMs\":n}");
        return;
    }

    // 两种写法都接受：对象 {"durationMs":n}，或裸值 5000 / null
    JsonVariant value;
    if (body.startsWith("{"))
    {
        if (!doc.containsKey("durationMs"))
        {
            sendError(400, "validationFailed", "durationMs required", "durationMs");
            return;
        }
        value = doc["durationMs"];
    }
    else
    {
        value = doc.as<JsonVariant>();
    }

    uint32_t durationMs = 0;
    if (!value.isNull())
    {
        if (!value.is<long>() && !value.is<unsigned long>())
        {
            sendError(400, "validationFailed", "durationMs must be a number or null", "durationMs");
            return;
        }
        const long n = value.as<long>();
        if (n < 0)
        {
            sendError(400, "validationFailed", "durationMs must be >= 0", "durationMs");
            return;
        }
        durationMs = static_cast<uint32_t>(n);
    }

    switch (DisplayManager.setAppDurationMs(name, durationMs))
    {
    case AppManageResult::Ok:
        sendJson(200, DisplayManager.getAppsJson());
        return;
    case AppManageResult::NoSuchApp:
        sendError(404, "notFound", "no such app", "name");
        return;
    case AppManageResult::InvalidValue:
        sendError(400, "validationFailed", "durationMs must be 0 (inherit) or 1000..60000", "durationMs");
        return;
    case AppManageResult::StorageError:
    default:
        sendError(500, "storageError", "could not persist app duration");
        return;
    }
}

// PUT /api/v1/apps/{name}/icon   body: {"icon":"fox_boot"} / {"icon":null}
// 绑定是"选择已有图标"，不涉及上传：上传走 /api/v1/icons/{name} 写进图标库，
// 这里只把某个 app 指向库里的一项。null 或空串 = 取消绑定，回到出厂默认。
void handleAppIconPut()
{
    const String appName = server.pathArg(0);

    StaticJsonDocument<128> doc;
    if (deserializeJson(doc, server.arg("plain")))
    {
        sendError(400, "invalidJson", "request body must be a JSON object");
        return;
    }
    if (!doc.containsKey("icon"))
    {
        sendError(400, "validationFailed", "icon required (string or null)", "icon");
        return;
    }

    const String icon = doc["icon"].isNull() ? String() : doc["icon"].as<String>();

    switch (DisplayManager.setAppIcon(appName, icon))
    {
    case AppIconResult::Ok:
        sendJson(200, DisplayManager.getAppsJson());
        return;
    case AppIconResult::NoSuchApp:
        sendError(404, "notFound", "no such app", "name");
        return;
    case AppIconResult::NoSuchIcon:
        sendError(404, "iconNotFound", "icon not found, upload it first", "icon");
        return;
    case AppIconResult::NotSupported:
        sendError(400, "validationFailed", "app does not support icons", "name");
        return;
    case AppIconResult::StorageError:
    default:
        sendError(500, "storageError", "could not persist icon binding");
        return;
    }
}

// ---- 天气应用 ----

// GET /api/v1/apps/Weather — 配置 + 当前数据 + 拉取诊断（source/lastFetchOk/lastError）
void handleWeatherGet()
{
    sendJson(200, DisplayManager.getWeatherJson());
}

// PUT /api/v1/apps/Weather/config
// 部分更新：{"lat":39.9,"lon":116.4,"autoUpdate":true,"intervalMin":10}
// lat/lon 必须成对出现；其余字段缺省表示不修改
void handleWeatherConfigPut()
{
    StaticJsonDocument<192> doc;
    if (deserializeJson(doc, server.arg("plain")))
    {
        sendError(400, "invalidJson", "request body must be a JSON object");
        return;
    }

    double lat = NAN, lon = NAN;
    if (doc.containsKey("lat") || doc.containsKey("lon"))
    {
        if (!doc["lat"].is<double>() || !doc["lon"].is<double>())
        {
            sendError(400, "validationFailed", "lat and lon must both be numbers", "lat");
            return;
        }
        lat = doc["lat"].as<double>();
        lon = doc["lon"].as<double>();
    }

    int8_t autoUpdate = -1;
    if (doc.containsKey("autoUpdate"))
    {
        if (!doc["autoUpdate"].is<bool>())
        {
            sendError(400, "validationFailed", "autoUpdate must be a bool", "autoUpdate");
            return;
        }
        autoUpdate = doc["autoUpdate"].as<bool>() ? 1 : 0;
    }

    int16_t intervalMin = 0;
    if (doc.containsKey("intervalMin"))
    {
        if (!doc["intervalMin"].is<int>())
        {
            sendError(400, "validationFailed", "intervalMin must be an int", "intervalMin");
            return;
        }
        intervalMin = doc["intervalMin"].as<int>();
    }

    if (!DisplayManager.setWeatherConfig(lat, lon, autoUpdate, intervalMin))
    {
        sendError(400, "validationFailed", "lat -90..90 / lon -180..180 (paired), intervalMin 1..180");
        return;
    }
    sendJson(200, DisplayManager.getWeatherJson());
}

// PUT /api/v1/apps/Weather/data — 手动推送一条天气数据，立即生效
// {"temp":12.5,"code":61,"text":"RAIN","windKmh":14.2,"gustKmh":21.0,"windDir":225}
// 字段都可缺省（但至少给一个）
void handleWeatherDataPut()
{
    // 6 个可选字段（含最长 48B 的 text）+ key 字符串池，256 余量吃紧，给足 384
    StaticJsonDocument<384> doc;
    if (deserializeJson(doc, server.arg("plain")))
    {
        sendError(400, "invalidJson", "request body must be a JSON object");
        return;
    }
    if (!doc.containsKey("temp") && !doc.containsKey("code") && !doc.containsKey("text") &&
        !doc.containsKey("windKmh") && !doc.containsKey("gustKmh") && !doc.containsKey("windDir"))
    {
        sendError(400, "validationFailed",
                  "at least one of temp/code/text/windKmh/gustKmh/windDir required");
        return;
    }

    float temp = NAN;
    if (doc.containsKey("temp"))
    {
        if (!doc["temp"].is<float>())
        {
            sendError(400, "validationFailed", "temp must be a number", "temp");
            return;
        }
        temp = doc["temp"].as<float>();
    }

    int code = -1;
    if (doc.containsKey("code"))
    {
        if (!doc["code"].is<int>())
        {
            sendError(400, "validationFailed", "code must be an int (WMO weather code)", "code");
            return;
        }
        code = doc["code"].as<int>();
    }

    String text;
    if (doc.containsKey("text"))
    {
        if (!doc["text"].is<const char *>())
        {
            sendError(400, "validationFailed", "text must be a string", "text");
            return;
        }
        text = doc["text"].as<String>();
        if (text.length() > 48)
        {
            sendError(400, "validationFailed", "text too long (max 48)", "text");
            return;
        }
    }

    float windKmh = NAN;
    if (doc.containsKey("windKmh"))
    {
        if (doc["windKmh"].isNull())
        {
            windKmh = NAN; // null = 清除风速（Wind 应用回落 NO DATA）
        }
        else if (!doc["windKmh"].is<float>() || doc["windKmh"].as<float>() < 0.0f)
        {
            sendError(400, "validationFailed", "windKmh must be a number >= 0 or null", "windKmh");
            return;
        }
        else
        {
            windKmh = doc["windKmh"].as<float>();
        }
    }

    float gustKmh = NAN;
    if (doc.containsKey("gustKmh"))
    {
        if (doc["gustKmh"].isNull())
        {
            gustKmh = NAN; // null = 清除阵风
        }
        else if (!doc["gustKmh"].is<float>() || doc["gustKmh"].as<float>() < 0.0f)
        {
            sendError(400, "validationFailed", "gustKmh must be a number >= 0 or null", "gustKmh");
            return;
        }
        else
        {
            gustKmh = doc["gustKmh"].as<float>();
        }
    }

    float windDir = NAN;
    if (doc.containsKey("windDir"))
    {
        if (doc["windDir"].isNull())
        {
            windDir = NAN; // null = 清除风向
        }
        else if (!doc["windDir"].is<float>() || doc["windDir"].as<float>() < 0.0f ||
                 doc["windDir"].as<float>() > 360.0f)
        {
            sendError(400, "validationFailed", "windDir must be degrees 0..360 or null", "windDir");
            return;
        }
        else
        {
            windDir = doc["windDir"].as<float>();
        }
    }

    DisplayManager.pushWeatherData(temp, code, text, windKmh, gustKmh, windDir);
    sendJson(200, DisplayManager.getWeatherJson());
}

// PUT /api/v1/apps/Weather/icons — 按天气类型绑定图标
// {"rain":"fox_boot","sun":null}   null/"" = 解绑回程序位图
// 先整体校验键与类型，再逐项应用（与 PATCH /display 一样没有事务，失败时前面的已生效）
void handleWeatherIconsPut()
{
    StaticJsonDocument<384> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.is<JsonObject>())
    {
        sendError(400, "invalidJson", "request body must be a JSON object");
        return;
    }
    if (doc.size() == 0)
    {
        sendError(400, "validationFailed", "at least one condition required");
        return;
    }

    for (JsonPair kv : doc.as<JsonObject>())
    {
        const String condition = kv.key().c_str();
        if (WeatherApp::conditionIndex(condition) < 0)
        {
            sendError(400, "validationFailed",
                      "unknown condition (sun/suncloud/cloud/fog/rain/snow/storm)", condition.c_str());
            return;
        }
        const JsonVariant value = kv.value();
        if (!value.isNull() && !value.is<const char *>())
        {
            sendError(400, "validationFailed", "icon must be a string or null", condition.c_str());
            return;
        }
    }

    for (JsonPair kv : doc.as<JsonObject>())
    {
        const String condition = kv.key().c_str();
        const JsonVariant value = kv.value();
        const String iconName = value.isNull() ? String() : value.as<String>();
        switch (DisplayManager.setWeatherIcon(condition, iconName))
        {
        case WeatherIconResult::Ok:
            break;
        case WeatherIconResult::NoSuchCondition:
            sendError(400, "validationFailed", "unknown condition", condition.c_str());
            return;
        case WeatherIconResult::NoSuchIcon:
            sendError(404, "iconNotFound", "icon not found, upload it first", condition.c_str());
            return;
        case WeatherIconResult::StorageError:
        default:
            sendError(500, "storageError", "could not persist icon binding", condition.c_str());
            return;
        }
    }
    sendJson(200, DisplayManager.getWeatherJson());
}

// POST /api/v1/apps/Weather/refresh — 立即拉取（异步：返回后下一次 tick 才真正发请求）
void handleWeatherRefreshPost()
{
    if (!DisplayManager.refreshWeather())
    {
        sendError(400, "validationFailed", "autoUpdate disabled or location not set");
        return;
    }
    sendJson(200, DisplayManager.getWeatherJson());
}

// GET /api/v1/apps/Wind/icons — 回读 8 方位绑定表（所有单位通用）
// {"N":null,"NE":"foo",...}
void handleWindIconsGet()
{
    sendJson(200, DisplayManager.getWindIconsJson());
}

// PUT /api/v1/apps/Wind/icons — 按方位绑定图标（所有单位通用）
// {"N":"north_arrow","SE":null}   null/"" = 解绑该方位回内置箭头
// 先整体校验键与类型，再逐项应用（与 PATCH /display 一样没有事务，失败时前面的已生效）
void handleWindIconsPut()
{
    StaticJsonDocument<384> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.is<JsonObject>())
    {
        sendError(400, "invalidJson", "request body must be a JSON object");
        return;
    }
    if (doc.size() == 0)
    {
        sendError(400, "validationFailed", "at least one direction required");
        return;
    }

    for (JsonPair kv : doc.as<JsonObject>())
    {
        const String direction = kv.key().c_str();
        if (WindApp::dirIndex(direction) < 0)
        {
            sendError(400, "validationFailed",
                      "unknown direction (N/NE/E/SE/S/SW/W/NW)", direction.c_str());
            return;
        }
        const JsonVariant value = kv.value();
        if (!value.isNull() && !value.is<const char *>())
        {
            sendError(400, "validationFailed", "icon must be a string or null", direction.c_str());
            return;
        }
    }

    for (JsonPair kv : doc.as<JsonObject>())
    {
        const String direction = kv.key().c_str();
        const JsonVariant value = kv.value();
        const String iconName = value.isNull() ? String() : value.as<String>();
        switch (DisplayManager.setWindIcon(direction, iconName))
        {
        case WindIconResult::Ok:
            break;
        case WindIconResult::NoSuchDirection:
            sendError(400, "validationFailed", "unknown direction", direction.c_str());
            return;
        case WindIconResult::NoSuchIcon:
            sendError(404, "iconNotFound", "icon not found, upload it first", direction.c_str());
            return;
        case WindIconResult::StorageError:
        default:
            sendError(500, "storageError", "could not persist icon binding", direction.c_str());
            return;
        }
    }
    sendJson(200, DisplayManager.getWindIconsJson());
}

// raw 上传的主 handler 留空：鉴权在 RAW_START 里做（连 body 都不收），
// 因此该路由不能走 requireAuth。用命名函数替代匿名 lambda，让 kRoutes[]
// 保持"全是标识符"的规整格式，便于 tools/gen_api_routes.py 解析。
void handleIconPutNoop() {}

// ROUTES_BEGIN
// 由 tools/gen_api_routes.py 解析，每行一条、字段顺序固定。
// 这是 API 路由的唯一真源：增删路由只改这里，docs/API.md §2 由脚本生成 / 校验。
// auth=false 的三类：纯静态页（/ui/notify、/update GET）、上传回调自验 token
//（/update POST、/api/v1/icons/{} PUT 的 RAW_START），语义与重构前逐条一致。
static const RouteDef kRoutes[] = {
    {HTTP_GET,    "/api/v1/version",                    handleVersion,                  nullptr,           true,  "固件版本"},
    {HTTP_GET,    "/api/v1/capabilities",               handleCapabilities,             nullptr,           true,  "能力探测（尺寸 / 图标上限 / 过渡名表 / 鉴权状态）"},
    {HTTP_GET,    "/api/v1/system",                     handleSystemGet,                nullptr,           true,  "鉴权配置状态"},
    {HTTP_PUT,    "/api/v1/system",                     handleSystemPut,                nullptr,           true,  "设置令牌 / 开关鉴权"},
    {HTTP_GET,    "/api/v1/device",                     handleDevice,                   nullptr,           true,  "设备与网络信息"},
    {HTTP_GET,    "/api/v1/display",                    handleDisplayGet,               nullptr,           true,  "显示配置与运行状态"},
    {HTTP_PATCH,  "/api/v1/display",                    handleDisplayPatch,             nullptr,           true,  "增量修改显示配置"},
    {HTTP_GET,    "/api/v1/display/screen",             handleScreenGet,                nullptr,           true,  "当前屏幕帧缓冲（逐像素）"},
    {HTTP_GET,    "/api/v1/notifications",              handleNotificationGet,          nullptr,           true,  "通知状态（active + 待播队列）"},
    {HTTP_POST,   "/api/v1/notifications",              handleNotificationPost,         nullptr,           true,  "发送滚动通知（入队）"},
    {HTTP_DELETE, "/api/v1/notifications/active",       handleNotificationDismiss,      nullptr,           true,  "关闭当前通知（自动弹下一条）"},
    {HTTP_DELETE, "/api/v1/notifications/queue",        handleNotificationQueueDelete,  nullptr,           true,  "清空待播队列（`?name=` 定点删同名）"},
    {HTTP_GET,    "/ui/notify",                         handleNotifyUiPage,             nullptr,           false, "通知推送卡片（内嵌网页，页面无鉴权）"},
    {HTTP_GET,    "/update",                            handleUpdatePage,               nullptr,           false, "OTA 固件升级页（内嵌网页，页面无鉴权）"},
    {HTTP_POST,   "/update",                            handleUpdateResult,             handleUpdateUpload,false, "OTA 固件上传（multipart，POST 走 X-Auth-Token 自验）"},
    {HTTP_GET,    "/api/v1/apps",                       handleAppsGet,                  nullptr,           true,  "应用列表、开关状态与图标绑定"},
    {HTTP_POST,   "/api/v1/apps/next",                  handleNextApp,                  nullptr,           true,  "切到下一个应用"},
    {HTTP_POST,   "/api/v1/apps/previous",              handlePreviousApp,              nullptr,           true,  "切到上一个应用"},
    {HTTP_PUT,    "/api/v1/apps/active",                handleActiveAppPut,             nullptr,           true,  "按名字切到指定应用"},
    {HTTP_PUT,    "/api/v1/apps/order",                 handleAppOrderPut,              nullptr,           true,  "设置轮换顺序与开关（全量语义）"},
    {HTTP_PUT,    "/api/v1/apps/{}/icon",               handleAppIconPut,               nullptr,           true,  "绑定 / 解绑应用图标"},
    {HTTP_PUT,    "/api/v1/apps/{}/enabled",            handleAppEnabledPut,            nullptr,           true,  "单个应用开关"},
    {HTTP_PUT,    "/api/v1/apps/{}/duration",           handleAppDurationPut,           nullptr,           true,  "单个应用显示时长覆盖（0/null=跟随全局）"},
    {HTTP_GET,    "/api/v1/apps/{}/settings",           handleAppSettingsGet,           nullptr,           true,  "该应用的个性化设置（颜色等）"},
    {HTTP_PATCH,  "/api/v1/apps/{}/settings",           handleAppSettingsPatch,         nullptr,           true,  "增量修改该应用的设置"},
    {HTTP_GET,    "/api/v1/apps/Weather",               handleWeatherGet,               nullptr,           true,  "天气配置 + 当前数据 + 拉取诊断"},
    {HTTP_PUT,    "/api/v1/apps/Weather/config",        handleWeatherConfigPut,         nullptr,           true,  "设置经纬度 / 自动拉取 / 周期"},
    {HTTP_PUT,    "/api/v1/apps/Weather/data",          handleWeatherDataPut,           nullptr,           true,  "手动推送一条天气数据"},
    {HTTP_PUT,    "/api/v1/apps/Weather/icons",         handleWeatherIconsPut,          nullptr,           true,  "按天气类型绑定图标"},
    {HTTP_POST,   "/api/v1/apps/Weather/refresh",       handleWeatherRefreshPost,       nullptr,           true,  "立即触发一次拉取"},
    {HTTP_GET,    "/api/v1/apps/Wind/icons",            handleWindIconsGet,             nullptr,           true,  "回读 8 方位图标绑定表（所有单位通用）"},
    {HTTP_PUT,    "/api/v1/apps/Wind/icons",            handleWindIconsPut,             nullptr,           true,  "按 8 方位绑定图标（所有单位通用）"},
    {HTTP_GET,    "/api/v1/icons",                      handleIconsGet,                 nullptr,           true,  "图标库（内置 + 已上传）"},
    {HTTP_PUT,    "/api/v1/icons/{}",                   handleIconPutNoop,              handleIconPutRaw,  false, "上传图标（原始 NCI2 字节流；鉴权在 RAW_START 自验）"},
    {HTTP_DELETE, "/api/v1/icons/{}",                   handleIconDelete,               nullptr,           true,  "删除图标并自动解绑"},
};
// ROUTES_END

void addApiHandlers()
{
    // 只读这几个请求头；其余不保留，省 RAM。
    // If-None-Match 必须在此登记，否则 server.header() 恒返回空串，
    // 预览的条件请求会静默退化成每次全量 200。
    static const char *collectedHeaders[] = {
        "Access-Control-Request-Private-Network", AUTH_HEADER, "If-None-Match"};
    server.collectHeaders(collectedHeaders, 3);
    server.onNotFound(handleUnmatched);

    for (const RouteDef &r : kRoutes)
    {
        // 鉴权统一在这里包装，不再每条路由手写 requireAuth(...)。
        // 函数指针在此转成 THandlerFunction，静态表本身不占 std::function 的 RAM
        WebServer::THandlerFunction fn = r.auth
                                             ? requireAuth(r.handler)
                                             : WebServer::THandlerFunction(r.handler);
        const WebServer::THandlerFunction ufn(r.uploadHandler);
        // 含 {} 的走 UriBraces，其余走精确匹配 Uri —— 与重构前的注册方式一致
        const bool hasArgs = strchr(r.path, '{') != nullptr;
        if (r.uploadHandler)
        {
            if (hasArgs)
                server.on(UriBraces(r.path), r.method, fn, ufn);
            else
                server.on(Uri(r.path), r.method, fn, ufn);
        }
        else
        {
            if (hasArgs)
                server.on(UriBraces(r.path), r.method, fn);
            else
                server.on(Uri(r.path), r.method, fn);
        }
    }
}
}

ServerManager_ &ServerManager_::getInstance()
{
    static ServerManager_ instance;
    return instance;
}

ServerManager_ &ServerManager = ServerManager.getInstance();

void ServerManager_::setup()
{   
    const SecuritySettings security = SettingsStore.loadSecurity();
    apiToken = security.apiToken;
    apiAuthEnabled = security.apiAuthEnabled && apiToken.length() >= API_TOKEN_MIN;

    WiFi.setHostname(HOSTNAME.c_str());
    ews.onConnectState(handleWifiConnectState);
    // 凭据保存成功、即将重启：屏幕显示 REBOOT（改凭据重启后生效，不再热切换）
    ews.onBeforeReboot([]() {
        DisplayManager.setProvisioningStatus(ProvisioningDisplayStatus::Rebooting);
    });
    // /scan 的 WiFi.scanNetworks() 是同步阻塞，期间把渲染托管给独立任务
    ews.onBlockingWork([](bool begin) {
        if (begin)
            DisplayManager.beginBlockingRender();
        else
            DisplayManager.endBlockingRender();
    });
    myIP = ews.startWiFi(10000, HOSTNAME.c_str(), "12345678");
    isConnected = !(myIP == IPAddress(192, 168, 4, 1));
    if (DEBUG_MODE)
        DEBUG_PRINTF("My IP: %d.%d.%d.%d", myIP[0], myIP[1], myIP[2], myIP[3]);

    ews.begin();
    addApiHandlers();

    if (!MDNS.begin(HOSTNAME))
    {
        if (DEBUG_MODE)
            DEBUG_PRINTLN(F("Error starting mDNS"));
    }
    else
    {
        MDNS.addService("http", "tcp", 80);
        MDNS.addService("neoclock", "tcp", 80);

        // 添加设备信息
        MDNS.addServiceTxt("neoclock", "tcp", "device", "NeoClock");
        MDNS.addServiceTxt("neoclock", "tcp", "version", "1.0");
    }

    // configTzTime 只下发配置、不阻塞；NTP 由系统后台同步。
    // 这里绝不能调 getLocalTime() 等同步——它默认阻塞最长 5s，画面会冻住。
    configTzTime(NTP_TZ.c_str(), NTP_SERVER.c_str());
}

void ServerManager_::tick()
{
    ews.run();
}

void ServerManager_::erase()
{
    if (DEBUG_MODE)
        DEBUG_PRINTLN(F("Erasing WiFi settings and rebooting..."));
    // 恢复出厂：连 API token 一起清掉，否则忘记 token 就再也进不去
    SecuritySettings blank;
    SettingsStore.saveSecurity(blank);
    WiFi.disconnect(true, true);
    delay(300);
    ESP.restart();
}
