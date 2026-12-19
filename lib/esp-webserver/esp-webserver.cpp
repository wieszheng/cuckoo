#include "esp-webserver.h"

#include <ArduinoJson.h>

// 失败态在屏幕上停留的时长，与 DisplayManager 的 PROV_FAIL_HOLD_MS 保持一致：
// 要留够 "FAIL" 停留 + 滚完一遍原因的时间，否则原因还没滚出来就切回 SETUP
constexpr uint32_t CONNECT_FAIL_HOLD_MS = 5200;

// 提交凭据后延迟重启：先让 HTTP 200 响应发完，主循环继续刷屏显示 REBOOT。
// 对齐 awtrix-ng「改凭据必须重启才生效」，但不等后台重试、也不热切换。
constexpr uint32_t REBOOT_DELAY_MS = 1500;

ESPWebServer::ESPWebServer(WebServer &server)
{
    webserver = &server;
}

void ESPWebServer::run()
{
    // 提交新凭据后延迟重启：HTTP 200 已发出，屏幕刷完 REBOOT 提示再走
    if (m_rebootPending && static_cast<int32_t>(millis() - m_rebootAtMs) >= 0)
    {
        m_rebootPending = false;
        Serial.println("Rebooting to apply saved WiFi credentials...");
        ESP.restart();
        return;
    }

    webserver->handleClient();
    updateConnectState();

    if (m_apmode)
        dnsServer.processNextRequest();

    unsigned long currentMillis = millis();
    if ((WiFi.status() != WL_CONNECTED) && (currentMillis - previousMillis >= interval) && !m_apmode && !m_rebootPending)
    {
        Serial.println("Reconnecting to WiFi...");
        WiFi.disconnect();
        WiFi.reconnect();
        previousMillis = currentMillis;
    }
}

bool ESPWebServer::begin()
{
    webserver->on("/", HTTP_GET, std::bind(&ESPWebServer::handleRoot, this));
    webserver->on("/scan", HTTP_GET, std::bind(&ESPWebServer::handleScanNetworks, this));
    webserver->on("/connect", HTTP_POST, std::bind(&ESPWebServer::handleConnect, this));
    webserver->on("/status", HTTP_GET, std::bind(&ESPWebServer::handleStatus, this));
    webserver->on("/restart", HTTP_GET, std::bind(&ESPWebServer::handleRestart, this));
    webserver->on("/ipaddress", HTTP_GET, std::bind(&ESPWebServer::getIpAddress, this));

    webserver->enableCORS(true);
    webserver->setContentLength(1024);
    webserver->begin();
    return true;
}

void ESPWebServer::handleRoot()
{
    webserver->sendHeader(PSTR("Content-Encoding"), "gzip");
    webserver->send_P(200, "text/html", SETUP_HTML, SETUP_HTML_SIZE);
}

void ESPWebServer::handleScanNetworks()
{
    // WiFi.scanNetworks() 是同步阻塞（1~3s），期间 loop() 不跑、画面会冻住。
    // 用上层注册的渲染托管把这个窗口盖住，和图标上传用同一套机制。
    if (m_blockingCallback)
        m_blockingCallback(true);
    int n = WiFi.scanNetworks();
    if (m_blockingCallback)
        m_blockingCallback(false);
    if (n == 0)
    {
        webserver->send(200, "application/json", "{\"networks\":[]}");
        return;
    }

    String json = "{\"networks\":[";
    for (int i = 0; i < n; i++)
    {
        if (i)
            json += ",";
        json += "{\"ssid\":\"" + WiFi.SSID(i) + "\",\"rssi\":" + String(WiFi.RSSI(i)) +
                ",\"secure\":" + String(WiFi.encryptionType(i) != WIFI_AUTH_OPEN ? 1 : 0) +
                ",\"channel\":" + String(WiFi.channel(i)) + "}";
    }
    json += "],\"count\":" + String(n) + "}";
    webserver->send(200, "application/json", json);
}

void ESPWebServer::handleConnect()
{
    // 重启倒计时内重复提交：幂等返回，不重复写 NVS、也不重置重启计时器
    if (m_rebootPending)
    {
        webserver->send(200, "application/json", "{\"ok\":1,\"rebootRequired\":true}");
        return;
    }

    String ssid, pass;

    if (webserver->hasArg("ssid"))
        ssid = webserver->arg("ssid");

    if (webserver->hasArg("password"))
        pass = webserver->arg("password");

    if (!ssid.length() && webserver->hasArg("plain"))
    {
        StaticJsonDocument<256> doc;
        DeserializationError error = deserializeJson(doc, webserver->arg("plain"));
        if (!error)
        {
            ssid = doc["ssid"].as<String>();
            pass = doc["password"].as<String>();
        }
    }

    if (!ssid.length())
    {
        finishConnectFailed("ssid_required");
        webserver->send(400, "application/json", "{\"ok\":0,\"state\":3,\"error\":\"ssid_required\"}");
        return;
    }

    // 对齐 awtrix-ng：改凭据只在重启后生效。提交只把 ssid/password 写进
    // ESP-IDF 的 STA NVS 配置（startWiFi() 开机用 esp_wifi_get_config 读回），
    // 不再在运行时 WiFi.begin() 热切换——那会让正在使用的 AP 门户瞬间消失，
    // 且连接失败时无法可靠回显结果。
    // persistent 参数已移除：重启模型下「不保存」没有意义，一律持久化。
    persistStationConfig(ssid, pass, true);
    scheduleReboot();

    // 200 + rebootRequired：前端不再轮询 /status 等连接结果，改为提示重启
    webserver->send(200, "application/json", "{\"ok\":1,\"rebootRequired\":true}");
}

void ESPWebServer::scheduleReboot()
{
    m_rebootPending = true;
    m_rebootAtMs = millis() + REBOOT_DELAY_MS;
    if (m_rebootCallback)
        m_rebootCallback();
}

void ESPWebServer::onBeforeReboot(ESPWebServerRebootCallback callback)
{
    m_rebootCallback = callback;
}

void ESPWebServer::handleStatus()
{
    updateConnectState();

    int state = static_cast<int>(m_connectState);
    if (state == static_cast<int>(ESPWebServerConnectState::Idle))
        state = (WiFi.status() == WL_CONNECTED) ? 2 : 0;

    String json = "{\"state\":" + String(state);
    if (m_rebootPending)
        json += ",\"rebooting\":true";
    if (WiFi.status() == WL_CONNECTED)
    {
        json += ",\"ip\":\"";
        json += WiFi.localIP().toString();
        json += "\"";
    }
    if (m_connectError.length())
    {
        json += ",\"message\":\"";
        json += m_connectError;
        json += "\"";
    }
    json += "}";
    webserver->send(200, "application/json", json);
}

void ESPWebServer::handleRestart()
{
    Serial.println("RESTART");
    webserver->send(200, "application/json", "{\"ok\":1}");
    delay(1000);
    ESP.restart();
}

void ESPWebServer::getIpAddress()
{
    webserver->send(200, "text/json", WiFi.localIP().toString());
}

IPAddress ESPWebServer::setAPmode(const char *ssid, const char *psk)
{
    m_apmode = true;
    WiFi.mode(WIFI_AP_STA);
    WiFi.persistent(false);
    WiFi.softAP(ssid, psk);

    Serial.print(F("\nAP mode.\nServer IP address: "));
    Serial.println(WiFi.softAPIP());

    dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
    dnsServer.start(53, "*", WiFi.softAPIP());
    return WiFi.softAPIP();
}

IPAddress ESPWebServer::startWiFi(uint32_t timeout, const char *apSSID, const char *apPsw)
{
    IPAddress ip;
    m_timeout = timeout;
    WiFi.mode(WIFI_STA);

    wifi_config_t conf;
    esp_wifi_get_config(WIFI_IF_STA, &conf);

    const char *_ssid = reinterpret_cast<const char *>(conf.sta.ssid);
    const char *_pass = reinterpret_cast<const char *>(conf.sta.password);

    // 只要求 ssid 非空：开放网络密码为空是合法的，不能因为 strlen(_pass)==0
    // 就跳过连接直接进 AP（保存即重启模型下会让开放网络永远配不上）
    if (strlen(_ssid))
    {
        WiFi.begin(_ssid, strlen(_pass) ? _pass : nullptr, 0, 0, true);
        Serial.print(F("Connecting to "));
        Serial.println(_ssid);
        Serial.println(F("Password: ********"));

        uint32_t startTime = millis();
        while (WiFi.status() != WL_CONNECTED)
        {
            delay(300);
            Serial.print(".");

            if (millis() - startTime > m_timeout)
            {
                Serial.println(F("No connection after a while -> go in Access Point mode"));
                break;
            }
        }

        if (WiFi.status() == WL_CONNECTED)
        {
            WiFi.persistent(true);
            ip = WiFi.localIP();
            Serial.print(F("\n"));
            return ip;
        }
    }

    if (apSSID != nullptr && apPsw != nullptr)
        setAPmode(apSSID, apPsw);
    else
        setAPmode("NeoClock_AP", "123456789");

    ip = WiFi.softAPIP();
    Serial.print(F("\nAP mode.\nServer IP address: "));
    Serial.println(ip);
    Serial.println();
    return ip;
}

void ESPWebServer::updateConnectState()
{
    // 改凭据已改为「保存即重启」：不再有运行时 Connecting/Success 状态，
    // 这里只负责把参数校验失败（ssid_required）的提示在屏幕上停留一段时间后收回
    if (m_connectState == ESPWebServerConnectState::Failed &&
        millis() - m_connectSettledMs > CONNECT_FAIL_HOLD_MS)
    {
        m_connectState = ESPWebServerConnectState::Idle;
        m_connectError = "";
        if (m_connectCallback)
            m_connectCallback(m_connectState, "");
    }
}

void ESPWebServer::finishConnectFailed(const String &message)
{
    Serial.print("\nWiFi connect failed: ");
    Serial.println(message);

    m_connectState = ESPWebServerConnectState::Failed;
    m_connectSettledMs = millis();
    m_connectError = message;
    if (m_connectCallback)
        m_connectCallback(m_connectState, message.c_str());
}

void ESPWebServer::persistStationConfig(const String &ssid, const String &pass, bool persistent)
{
    // 命门：改凭据「保存即重启」全靠 esp_wifi_set_config() 把 STA 配置写进 NVS，
    // 开机 startWiFi() 才能用 esp_wifi_get_config() 读回。但 setAPmode() 调过
    // WiFi.persistent(false)，虽然按框架当前实现 storage 仍是 FLASH
    // （persistent(false) 只在 wifiLowLevelInit 首次执行时切 WIFI_STORAGE_RAM），
    // 这依赖隐晦的初始化时序。这里显式兜底，杜绝凭据只写 RAM、重启即丢。
    esp_wifi_set_storage(WIFI_STORAGE_FLASH);

    wifi_config_t stationConf;
    esp_wifi_get_config(WIFI_IF_STA, &stationConf);
    memset(&stationConf, 0, sizeof(stationConf));

    if (persistent)
    {
        // 留 1 字节给结尾的 '\0'：memset 已清零，但显式 -1 更稳妥，
        // 否则恰好填满 32/64 字节时 startWiFi() 的 strlen 会读越界
        memcpy(&stationConf.sta.ssid, ssid.c_str(), min(ssid.length(), sizeof(stationConf.sta.ssid) - 1));
        memcpy(&stationConf.sta.password, pass.c_str(), min(pass.length(), sizeof(stationConf.sta.password) - 1));
    }

    esp_wifi_set_config(WIFI_IF_STA, &stationConf);
}

void ESPWebServer::onConnectState(ESPWebServerConnectCallback callback)
{
    m_connectCallback = callback;
}

void ESPWebServer::onBlockingWork(ESPWebServerBlockingCallback callback)
{
    m_blockingCallback = callback;
}
