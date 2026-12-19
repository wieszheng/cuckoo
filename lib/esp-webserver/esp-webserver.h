#ifndef ESP_WEB_SERVER_H
#define ESP_WEB_SERVER_H

#include <Arduino.h>

#include <esp_wifi.h>
#include <WebServer.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>

#include "index_html.h"

enum class ESPWebServerConnectState : uint8_t
{
    Idle = 0,
    Connecting = 1,
    Success = 2,
    Failed = 3
};

// state + 失败原因（成功/连接中为空串），供屏幕显示反馈使用
using ESPWebServerConnectCallback = void (*)(ESPWebServerConnectState state, const char *message);
// 同步阻塞操作（WiFi 扫描等）开始/结束通知：上层借此托管渲染，避免画面冻住
using ESPWebServerBlockingCallback = void (*)(bool begin);
// 凭据已写入 NVS、设备即将重启（屏幕显示 REBOOT）。对齐 ng：改凭据只在重启后生效
using ESPWebServerRebootCallback = void (*)();

class ESPWebServer
{
private:
    DNSServer dnsServer;

    unsigned long previousMillis = 0;
    unsigned long interval = 10000;

    bool m_fsOK = false;
    bool m_apmode = false;
    ESPWebServerConnectCallback m_connectCallback = nullptr;
    ESPWebServerBlockingCallback m_blockingCallback = nullptr;
    ESPWebServerRebootCallback m_rebootCallback = nullptr;

    // 保存凭据后延迟重启：让 HTTP 响应先发出、主循环继续刷屏显示 REBOOT
    bool m_rebootPending = false;
    uint32_t m_rebootAtMs = 0;

    uint32_t m_timeout = 10000;
    // 现在只用于参数校验失败（ssid_required）的提示状态；运行时连接已改由重启完成
    ESPWebServerConnectState m_connectState = ESPWebServerConnectState::Idle;
    uint32_t m_connectSettledMs = 0;
    String m_connectError;

    void handleRoot();
    void handleScanNetworks();
    void handleConnect();
    void handleStatus();
    void handleRestart();
    void handleNotFound();
    void getIpAddress();

    void scheduleReboot();
    void updateConnectState();
    void finishConnectFailed(const String &message);
    void persistStationConfig(const String &ssid, const String &pass, bool persistent);

public:
    WebServer *webserver;

    ESPWebServer(WebServer &server);

    bool begin();
    void run();

    IPAddress setAPmode(const char *ssid, const char *psk);
    IPAddress startWiFi(uint32_t timeout, const char *apSSID, const char *apPsw);
    void onConnectState(ESPWebServerConnectCallback callback);
    void onBlockingWork(ESPWebServerBlockingCallback callback);
    void onBeforeReboot(ESPWebServerRebootCallback callback);
};

#endif
