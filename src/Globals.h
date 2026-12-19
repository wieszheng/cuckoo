#ifndef GLOBALS_H
#define GLOBALS_H

#include <Arduino.h>


#define DEBUG

#ifdef DEBUG
#define DEBUG_PRINTLN(x)    \
  {                         \
    Serial.print("[");      \
    Serial.print(millis()); \
    Serial.print("] [");    \
    Serial.print(__func__); \
    Serial.print("]: ");    \
    Serial.println(x);      \
  }
#define DEBUG_PRINTF(format, ...)                                                        \
  {                                                                                      \
    String formattedMessage = "[" + String(millis()) + "] [" + String(__func__) + "]: "; \
    Serial.print(formattedMessage);                                                      \
    Serial.printf(format, ##__VA_ARGS__);                                                \
    Serial.println();                                                                    \
  }
#else
#define DEBUG_PRINTLN(x)
#define DEBUG_PRINTF(format, ...)
#endif

void loadSettings();
String getDeviceId();

extern bool DEBUG_MODE;
extern String HOSTNAME;

extern String NTP_TZ;
extern String NTP_SERVER;
extern const char *VERSION;

// extern const char *uniqueID;

#endif
