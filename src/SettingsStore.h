#ifndef SETTINGSSTORE_H
#define SETTINGSSTORE_H

#include <Arduino.h>

#include "render/Transitions.h"

struct DisplaySettings
{
    uint8_t brightness = 64;
    bool power = true;
    uint32_t appDurationMs = 7000;
    // 过渡效果 ID：0=random，1..21 具体效果，22=none（见 render/Transitions.h）
    uint8_t transition = static_cast<uint8_t>(Transition::Slide);
    uint8_t transitionDirection = 0;  // 0=normal, 1=reverse
    uint16_t transitionDurationMs = 450;
    uint8_t timeFormat = 0;
    uint8_t dateFormat = 0;
    bool showWeekday = true;

    // 全局文字颜色：app 没设自己的 textColor 时回落到它
    uint32_t textColor = 0xFFFFFF;

    // 夜间低亮度模式
    bool nightMode = false;
    uint8_t nightBrightness = 8;
    uint8_t nightStartHour = 23;
    uint8_t nightEndHour = 7;

    // 光敏电阻自动亮度（LDR 分压接 GPIO34，ADC1 与 WiFi 兼容）。
    // 开启后亮度跟随环境光，在 [nightBrightness, brightness] 区间映射；
    // ldrAdcDark/ldrAdcBright 是校准用的 ADC 原始值（暗室/亮室实测），
    // 支持两种接线方向（dark > bright 也行，映射自动反向）
    bool autoBrightness = false;
    uint16_t ldrAdcDark = 500;
    uint16_t ldrAdcBright = 3500;
    // 光照→亮度映射曲线指数（0.5..4.0，默认 2.2；1.0 = 线性）与
    // 指数平滑时间常数 tau（0..10000ms，默认 1500；0 = 不平滑）。
    // 与 awtrix-ng 的 LightConfig.gamma / smoothingMs 对齐。
    float ldrGamma = 2.2f;
    uint16_t ldrSmoothingMs = 1500;

    // 出帧 gamma 曲线（0.5..4.0，默认 2.2）：补偿 WS2812 的非线性响应，
    // 低亮度下颜色更饱满；1.0 = 关闭（旧行为）
    float gamma = 2.2f;
};

// API 访问控制。关闭时任何人同网段可调 API；开启后必须带 X-Auth-Token。
struct SecuritySettings
{
    bool apiAuthEnabled = false;
    String apiToken;   // 8..32 字符；为空表示未设置
};

class SettingsStore_
{
private:
    SettingsStore_() = default;

public:
    static SettingsStore_ &getInstance();

    DisplaySettings loadDisplay(const DisplaySettings &defaults = DisplaySettings());
    void saveDisplay(const DisplaySettings &settings);
    void resetDisplay();

    SecuritySettings loadSecurity();
    void saveSecurity(const SecuritySettings &settings);

    // app → 图标名绑定。独立 namespace：清空显示设置不会把图标绑定一起抹掉。
    // iconName 为空表示清除绑定（回到 app 的出厂默认图标）。
    String loadAppIcon(const String &appName);
    bool saveAppIcon(const String &appName, const String &iconName);

    // 应用轮换的 order / disabled 名单（逗号分隔的 app 名），空串 = 未存/无禁用。
    // 与图标绑定分开存（namespace "appsorder"），两份名单互相独立。
    String loadAppOrder();
    String loadAppDisabled();
    bool saveAppOrder(const String &csv);
    bool saveAppDisabled(const String &csv);

    // 单个 app 的显示时长覆盖（ms），0 = 未设置（轮换时用全局 appDurationMs）。
    // 独立 namespace：key 是 app 名，value 是 u32。
    uint32_t loadAppDuration(const String &appName);
    bool saveAppDuration(const String &appName, uint32_t durationMs);
};

extern SettingsStore_ &SettingsStore;

#endif
