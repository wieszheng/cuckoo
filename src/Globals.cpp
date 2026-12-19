#include "Globals.h"    
#include "Preferences.h"
#include <WiFi.h>   

Preferences Settings;

String getDeviceId()
{
    uint8_t mac[6];
    WiFi.macAddress(mac);
    char macStr[24];
    snprintf(macStr, sizeof(macStr), "NeoClock_%02x%02x%02x", mac[3], mac[4], mac[5]);
    if (DEBUG_MODE)
        DEBUG_PRINTLN(macStr);
    return String(macStr);
}

void loadSettings()
{
    if (DEBUG_MODE)
        DEBUG_PRINTLN(F("Loading Usersettings"));
    Settings.begin("neoclock", false);

    HOSTNAME = getDeviceId();
    NTP_TZ = Settings.getString("ntpTz", "CST-8");
    NTP_SERVER = Settings.getString("ntpServer", "ntp.aliyun.com");
}

bool DEBUG_MODE = true;
String HOSTNAME = "";

String NTP_TZ = "CST-8";
String NTP_SERVER = "ntp.aliyun.com";
const char *VERSION = "0.1.0";
