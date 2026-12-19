#include "SettingsStore.h"

#include <Preferences.h>

namespace
{
constexpr const char *NAMESPACE = "display";
constexpr const char *KEY_BRIGHTNESS = "brightness";
constexpr const char *KEY_POWER = "power";
constexpr const char *KEY_APP_TIME = "appTime";
constexpr const char *KEY_TRANSITION = "transition";
constexpr const char *KEY_TRANSITION_MS = "transMs";
constexpr const char *KEY_TRANS_DIR = "transDir";
constexpr const char *KEY_TRANS_SCHEMA = "transVer";
constexpr uint8_t TRANS_SCHEMA = 2;
constexpr const char *KEY_TIME_FORMAT = "timeFmt";
constexpr const char *KEY_DATE_FORMAT = "dateFmt";
constexpr const char *KEY_WEEKDAY = "weekday";
constexpr const char *KEY_TEXT_COLOR = "textCol";

constexpr const char *KEY_NIGHT_MODE = "nightOn";
constexpr const char *KEY_NIGHT_BRIGHT = "nightBri";
constexpr const char *KEY_NIGHT_START = "nightStart";
constexpr const char *KEY_NIGHT_END = "nightEnd";
constexpr const char *KEY_GAMMA = "gamma";
constexpr const char *KEY_AUTO_BRIGHT = "autoBrt";
constexpr const char *KEY_LDR_DARK = "ldrDark";
constexpr const char *KEY_LDR_BRIGHT = "ldrBright";
constexpr const char *KEY_LDR_GAMMA = "ldrGamma";
constexpr const char *KEY_LDR_SMOOTH = "ldrSmooth";

// 独立 namespace：清空显示设置时不会把 API token 一起抹掉
constexpr const char *SEC_NAMESPACE = "security";
constexpr const char *KEY_API_AUTH = "authOn";
constexpr const char *KEY_API_TOKEN = "token";
constexpr size_t API_TOKEN_MIN = 8;
constexpr size_t API_TOKEN_MAX = 32;

// app 图标绑定：key 就是 app 名（NVS key 上限 15 字符），value 是图标名
constexpr const char *APPICON_NAMESPACE = "appicons";
constexpr size_t APPICON_KEY_MAX = 15;
constexpr size_t APPICON_NAME_MAX = 31;

// 应用轮换名单：order/disabled 各存一个逗号分隔字符串
constexpr const char *APPORDER_NAMESPACE = "appsorder";
// 单 app 显示时长覆盖：key 是 app 名，value 是 ms（u32）；key 上限与 appicons 相同
constexpr const char *APPDUR_NAMESPACE = "appdurs";
constexpr const char *KEY_APP_ORDER = "order";
constexpr const char *KEY_APP_DISABLED = "disabled";
constexpr size_t APPORDER_CSV_MAX = 160; // 8 个应用 × (15 名 + 逗号)，留一倍余量

bool validIconName(const String &name)
{
    if (name.length() == 0 || name.length() > APPICON_NAME_MAX)
        return false;
    for (size_t i = 0; i < name.length(); ++i)
    {
        const char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return false;
    }
    return true;
}

// 旧固件的过渡枚举：0 none / 1 slide / 2 fade / 3 wipe / 4 dissolve / 5 zoom。
// 现在的 ID 空间是 22 个效果的注册表（见 render/Transitions.h），读到旧版本号时按语义映射一次，
// 免得升级后用户原来的选择忽然变成别的手感。
uint8_t migrateLegacyTransition(uint8_t legacy)
{
    switch (legacy)
    {
    case 0:
        return kTransitionIdNone;
    case 1:
        return static_cast<uint8_t>(Transition::Slide);
    case 2:
        return static_cast<uint8_t>(Transition::Fade);
    case 3:
        return static_cast<uint8_t>(Transition::Reload);  // 旧的 wipe ≈ 垂直硬边刷新
    case 4:
        return static_cast<uint8_t>(Transition::Pixelate);  // 旧的 dissolve ≈ 逐像素溶解
    case 5:
        return static_cast<uint8_t>(Transition::Zoom);
    default:
        return static_cast<uint8_t>(Transition::Slide);
    }
}
}

SettingsStore_ &SettingsStore_::getInstance()
{
    static SettingsStore_ instance;
    return instance;
}

SettingsStore_ &SettingsStore = SettingsStore.getInstance();

DisplaySettings SettingsStore_::loadDisplay(const DisplaySettings &defaults)
{
    Preferences prefs;
    DisplaySettings settings = defaults;

    if (!prefs.begin(NAMESPACE, true))
        return settings;

    settings.brightness = prefs.getUChar(KEY_BRIGHTNESS, defaults.brightness);
    settings.power = prefs.getBool(KEY_POWER, defaults.power);
    settings.appDurationMs = prefs.getUInt(KEY_APP_TIME, defaults.appDurationMs);
    settings.transition = prefs.getUChar(KEY_TRANSITION, defaults.transition);
    settings.transitionDirection = prefs.getUChar(KEY_TRANS_DIR, defaults.transitionDirection);
    const uint8_t transitionSchema = prefs.getUChar(KEY_TRANS_SCHEMA, 1);
    settings.transitionDurationMs = prefs.getUShort(KEY_TRANSITION_MS, defaults.transitionDurationMs);
    settings.timeFormat = prefs.getUChar(KEY_TIME_FORMAT, defaults.timeFormat);
    settings.dateFormat = prefs.getUChar(KEY_DATE_FORMAT, defaults.dateFormat);
    settings.showWeekday = prefs.getBool(KEY_WEEKDAY, defaults.showWeekday);
    settings.textColor = prefs.getUInt(KEY_TEXT_COLOR, defaults.textColor);

    settings.nightMode = prefs.getBool(KEY_NIGHT_MODE, defaults.nightMode);
    settings.nightBrightness = prefs.getUChar(KEY_NIGHT_BRIGHT, defaults.nightBrightness);
    settings.nightStartHour = prefs.getUChar(KEY_NIGHT_START, defaults.nightStartHour);
    settings.nightEndHour = prefs.getUChar(KEY_NIGHT_END, defaults.nightEndHour);
    settings.gamma = prefs.getFloat(KEY_GAMMA, defaults.gamma);
    settings.autoBrightness = prefs.getBool(KEY_AUTO_BRIGHT, defaults.autoBrightness);
    settings.ldrAdcDark = prefs.getUShort(KEY_LDR_DARK, defaults.ldrAdcDark);
    settings.ldrAdcBright = prefs.getUShort(KEY_LDR_BRIGHT, defaults.ldrAdcBright);
    settings.ldrGamma = prefs.getFloat(KEY_LDR_GAMMA, defaults.ldrGamma);
    settings.ldrSmoothingMs = prefs.getUShort(KEY_LDR_SMOOTH, defaults.ldrSmoothingMs);
    prefs.end();

    // Guard values in case a future/old firmware stored something invalid.
    if (settings.appDurationMs != 0 && settings.appDurationMs < 1000)
        settings.appDurationMs = defaults.appDurationMs;
    if (transitionSchema < TRANS_SCHEMA)
    {
        settings.transition = migrateLegacyTransition(settings.transition);
        settings.transitionDirection = defaults.transitionDirection;
    }
    if (settings.transition >= kTransitionIdCount)
        settings.transition = defaults.transition;
    if (settings.transitionDirection > 1)
        settings.transitionDirection = defaults.transitionDirection;
    if (settings.transitionDurationMs > 3000)
        settings.transitionDurationMs = defaults.transitionDurationMs;
    if (settings.timeFormat > 4)
        settings.timeFormat = defaults.timeFormat;
    if (settings.dateFormat > 3)
        settings.dateFormat = defaults.dateFormat;
    if (settings.nightStartHour > 23)
        settings.nightStartHour = defaults.nightStartHour;
    if (settings.nightEndHour > 23)
        settings.nightEndHour = defaults.nightEndHour;
    if (settings.gamma < 0.5f || settings.gamma > 4.0f)
        settings.gamma = defaults.gamma;

    return settings;
}

void SettingsStore_::saveDisplay(const DisplaySettings &settings)
{
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, false))
        return;

    prefs.putUChar(KEY_BRIGHTNESS, settings.brightness);
    prefs.putBool(KEY_POWER, settings.power);
    prefs.putUInt(KEY_APP_TIME, settings.appDurationMs);
    prefs.putUChar(KEY_TRANSITION, settings.transition);
    prefs.putUChar(KEY_TRANS_DIR, settings.transitionDirection);
    prefs.putUChar(KEY_TRANS_SCHEMA, TRANS_SCHEMA);
    prefs.putUShort(KEY_TRANSITION_MS, settings.transitionDurationMs);
    prefs.putUChar(KEY_TIME_FORMAT, settings.timeFormat);
    prefs.putUChar(KEY_DATE_FORMAT, settings.dateFormat);
    prefs.putBool(KEY_WEEKDAY, settings.showWeekday);
    prefs.putUInt(KEY_TEXT_COLOR, settings.textColor);

    prefs.putBool(KEY_NIGHT_MODE, settings.nightMode);
    prefs.putUChar(KEY_NIGHT_BRIGHT, settings.nightBrightness);
    prefs.putUChar(KEY_NIGHT_START, settings.nightStartHour);
    prefs.putUChar(KEY_NIGHT_END, settings.nightEndHour);
    prefs.putFloat(KEY_GAMMA, settings.gamma);
    prefs.putBool(KEY_AUTO_BRIGHT, settings.autoBrightness);
    prefs.putUShort(KEY_LDR_DARK, settings.ldrAdcDark);
    prefs.putUShort(KEY_LDR_BRIGHT, settings.ldrAdcBright);
    prefs.putFloat(KEY_LDR_GAMMA, settings.ldrGamma);
    prefs.putUShort(KEY_LDR_SMOOTH, settings.ldrSmoothingMs);
    prefs.end();
}

void SettingsStore_::resetDisplay()
{
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, false))
        return;
    prefs.clear();
    prefs.end();
}

SecuritySettings SettingsStore_::loadSecurity()
{
    SecuritySettings settings;
    Preferences prefs;
    if (!prefs.begin(SEC_NAMESPACE, true))
        return settings;

    settings.apiToken = prefs.getString(KEY_API_TOKEN, "");
    settings.apiAuthEnabled = prefs.getBool(KEY_API_AUTH, false);
    prefs.end();

    if (settings.apiToken.length() < API_TOKEN_MIN || settings.apiToken.length() > API_TOKEN_MAX)
        settings.apiToken = "";
    // 没有 token 就没有鉴权可言，避免"开了但谁都能过"
    if (settings.apiToken.length() == 0)
        settings.apiAuthEnabled = false;
    return settings;
}

void SettingsStore_::saveSecurity(const SecuritySettings &settings)
{
    Preferences prefs;
    if (!prefs.begin(SEC_NAMESPACE, false))
        return;

    prefs.putString(KEY_API_TOKEN, settings.apiToken);
    prefs.putBool(KEY_API_AUTH, settings.apiAuthEnabled);
    prefs.end();
}

String SettingsStore_::loadAppIcon(const String &appName)
{
    // NVS key 超过 15 字符会被静默截断，宁可不存也不写坏别的键
    if (appName.length() == 0 || appName.length() > APPICON_KEY_MAX)
        return String();

    Preferences prefs;
    if (!prefs.begin(APPICON_NAMESPACE, true))
        return String();
    const String icon = prefs.getString(appName.c_str(), "");
    prefs.end();

    return validIconName(icon) ? icon : String();
}

bool SettingsStore_::saveAppIcon(const String &appName, const String &iconName)
{
    if (appName.length() == 0 || appName.length() > APPICON_KEY_MAX)
        return false;
    if (iconName.length() && !validIconName(iconName))
        return false;

    Preferences prefs;
    if (!prefs.begin(APPICON_NAMESPACE, false))
        return false;

    const bool ok = iconName.length() ? (prefs.putString(appName.c_str(), iconName) > 0)
                                      : prefs.remove(appName.c_str());
    prefs.end();
    return ok;
}

namespace
{
String loadCsv(const char *key)
{
    Preferences prefs;
    if (!prefs.begin(APPORDER_NAMESPACE, true))
        return String();
    const String csv = prefs.getString(key, "");
    prefs.end();
    return csv.length() <= APPORDER_CSV_MAX ? csv : String();
}

bool saveCsv(const char *key, const String &csv)
{
    if (csv.length() > APPORDER_CSV_MAX)
        return false;
    Preferences prefs;
    if (!prefs.begin(APPORDER_NAMESPACE, false))
        return false;
    const bool ok = csv.length() ? (prefs.putString(key, csv) > 0) : prefs.remove(key);
    prefs.end();
    return ok;
}
}

String SettingsStore_::loadAppOrder()
{
    return loadCsv(KEY_APP_ORDER);
}

String SettingsStore_::loadAppDisabled()
{
    return loadCsv(KEY_APP_DISABLED);
}

bool SettingsStore_::saveAppOrder(const String &csv)
{
    return saveCsv(KEY_APP_ORDER, csv);
}

bool SettingsStore_::saveAppDisabled(const String &csv)
{
    return saveCsv(KEY_APP_DISABLED, csv);
}

// ---------- 单 app 显示时长 ----------

uint32_t SettingsStore_::loadAppDuration(const String &appName)
{
    if (!appName.length() || appName.length() > APPICON_KEY_MAX)
        return 0;
    Preferences prefs;
    if (!prefs.begin(APPDUR_NAMESPACE, true))
        return 0;
    const uint32_t value = prefs.getUInt(appName.c_str(), 0);
    prefs.end();
    return value;
}

bool SettingsStore_::saveAppDuration(const String &appName, uint32_t durationMs)
{
    if (!appName.length() || appName.length() > APPICON_KEY_MAX)
        return false;
    Preferences prefs;
    if (!prefs.begin(APPDUR_NAMESPACE, false))
        return false;
    // 0 = 恢复继承全局：删掉 key，保持 NVS 干净
    const bool ok = durationMs ? (prefs.putUInt(appName.c_str(), durationMs) > 0)
                               : (prefs.remove(appName.c_str()) || true);
    prefs.end();
    return ok;
}
