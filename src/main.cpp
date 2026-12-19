#include <Arduino.h>
#include "ServerManager.h"
#include "Globals.h"
#include "DisplayManager.h"
#include "ButtonManager.h"
#include "IconStore.h"


void setup() {
  Serial.begin(115200);
  loadSettings();
  IconStore.begin();
  DisplayManager.setup();
  // 动画任务先行：下面 ServerManager.setup() 的 WiFi 连接最长阻塞 10s，
  // 期间动画在独立任务里照常播放，画面不会冻住
  DisplayManager.startBootAnimation();
  ButtonManager.setup();
  ServerManager.setup();

  if (ServerManager.isConnected)
  {
    // timer_init();
    Serial.println("Connected to WiFi");
    DisplayManager.setProvisioningMode(false);

  }
  else
  {
    Serial.println("Failed to connect to WiFi");
    DisplayManager.setProvisioningMode(true);

  }
  // setup 的阻塞段结束：连上就先滚一遍 IP 地址再收尾，随后画布交给主循环
  DisplayManager.stopBootAnimation(ServerManager.isConnected ? "IP: " + ServerManager.myIP.toString() : "");
  delay(200);
}

void loop() {
  ServerManager.tick();
  ButtonManager.tick();
  DisplayManager.tick();
}

