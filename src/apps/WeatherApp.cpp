#include "apps/WeatherApp.h"

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "ColorUtil.h"
#include "Globals.h"
#include "IconStore.h"
#include "icons/IconData.h"
#include "icons/IconPlayer.h"

namespace
{
constexpr const char *NAMESPACE = "weather";
constexpr const char *KEY_LAT = "lat";
constexpr const char *KEY_LON = "lon";
constexpr const char *KEY_AUTO = "auto";
constexpr const char *KEY_INTERVAL = "interval";
constexpr const char *KEY_ICONS = "icons"; // csv: "sun=foo,rain=Bar"
constexpr const char *KEY_TEXT_COLOR = "tCol";
constexpr const char *KEY_COND_COLOR = "cCol";
constexpr size_t ICON_NAME_MAX = 31;

const char *const CONDITION_NAMES[] = {"sun", "suncloud", "cloud", "fog", "rain", "snow", "storm"};

// ---------- 8x8 天气图标（0 = 透明，PROGMEM，drawBitmap 直接画）----------
constexpr uint32_t C_SUN = 0xFFB000;
constexpr uint32_t C_CLOUD = 0x9AA4B0;
constexpr uint32_t C_RAIN = 0x4499FF;
constexpr uint32_t C_SNOW = 0xE8F4FF;
constexpr uint32_t C_BOLT = 0xFFDD33;
constexpr uint32_t C_FOG = 0x7A8288;

// 晴：中心 4x4 实心 + 四角斜光芒
const uint32_t GLYPH_SUN[64] PROGMEM = {
    C_SUN, 0, 0, 0, 0, 0, 0, C_SUN,
    0, C_SUN, 0, 0, 0, 0, C_SUN, 0,
    0, 0, C_SUN, C_SUN, C_SUN, C_SUN, 0, 0,
    0, 0, C_SUN, C_SUN, C_SUN, C_SUN, 0, 0,
    0, 0, C_SUN, C_SUN, C_SUN, C_SUN, 0, 0,
    0, 0, C_SUN, C_SUN, C_SUN, C_SUN, 0, 0,
    0, C_SUN, 0, 0, 0, 0, C_SUN, 0,
    C_SUN, 0, 0, 0, 0, 0, 0, C_SUN,
};

// 多云：左上小太阳 + 右下云
const uint32_t GLYPH_SUN_CLOUD[64] PROGMEM = {
    C_SUN, 0, 0, 0, 0, 0, 0, 0,
    C_SUN, C_SUN, C_SUN, 0, 0, C_CLOUD, C_CLOUD, 0,
    0, C_SUN, 0, 0, C_CLOUD, C_CLOUD, C_CLOUD, 0,
    0, 0, 0, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD,
    0, 0, 0, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
};

// 阴：一朵云
const uint32_t GLYPH_CLOUD[64] PROGMEM = {
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, C_CLOUD, C_CLOUD, C_CLOUD, 0, 0, 0,
    0, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, 0, 0,
    C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD,
    0, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
};

// 雾：三条错位横线
const uint32_t GLYPH_FOG[64] PROGMEM = {
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, C_FOG, C_FOG, C_FOG, C_FOG, C_FOG, C_FOG, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    C_FOG, C_FOG, C_FOG, C_FOG, C_FOG, C_FOG, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, C_FOG, C_FOG, C_FOG, C_FOG, C_FOG, C_FOG,
    0, 0, 0, 0, 0, 0, 0, 0,
};

// 雨：云 + 两排斜雨丝
const uint32_t GLYPH_RAIN[64] PROGMEM = {
    0, 0, C_CLOUD, C_CLOUD, C_CLOUD, 0, 0, 0,
    0, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, 0, 0,
    C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, 0,
    0, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    C_RAIN, 0, 0, C_RAIN, 0, 0, C_RAIN, 0,
    0, C_RAIN, 0, 0, C_RAIN, 0, 0, C_RAIN,
    0, 0, 0, 0, 0, 0, 0, 0,
};

// 雪：云 + 散落雪点
const uint32_t GLYPH_SNOW[64] PROGMEM = {
    0, 0, C_CLOUD, C_CLOUD, C_CLOUD, 0, 0, 0,
    0, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, 0, 0,
    C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, 0,
    0, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, C_SNOW, 0, 0, C_SNOW, 0, 0, 0,
    0, 0, 0, C_SNOW, 0, 0, C_SNOW, 0,
    0, C_SNOW, 0, 0, 0, 0, 0, 0,
};

// 雷暴：云 + 折线闪电
const uint32_t GLYPH_STORM[64] PROGMEM = {
    0, 0, C_CLOUD, C_CLOUD, C_CLOUD, 0, 0, 0,
    0, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, 0, 0,
    C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, 0,
    0, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, C_CLOUD, 0, 0,
    0, 0, 0, C_BOLT, C_BOLT, 0, 0, 0,
    0, 0, C_BOLT, C_BOLT, 0, 0, 0, 0,
    0, 0, 0, C_BOLT, C_BOLT, 0, 0, 0,
    0, 0, C_BOLT, 0, 0, 0, 0, 0,
};

}

const char *WeatherApp::name() const
{
    return "Weather";
}

const char *WeatherApp::conditionName(uint8_t index)
{
    return index < CONDITION_COUNT ? CONDITION_NAMES[index] : nullptr;
}

int WeatherApp::conditionIndex(const String &name)
{
    for (uint8_t i = 0; i < CONDITION_COUNT; ++i)
        if (name.equalsIgnoreCase(CONDITION_NAMES[i]))
            return i;
    return -1;
}

// ---------- 配置 ----------

void WeatherApp::loadConfigIfNeeded()
{
    if (configLoaded_)
        return;
    configLoaded_ = true;
    Preferences prefs;
    if (prefs.begin(NAMESPACE, true))
    {
        lat_ = prefs.getDouble(KEY_LAT, 0.0);
        lon_ = prefs.getDouble(KEY_LON, 0.0);
        autoUpdate_ = prefs.getBool(KEY_AUTO, false);
        intervalMin_ = prefs.getUShort(KEY_INTERVAL, DEFAULT_INTERVAL_MIN);

        // 颜色：缺 key = 未配置（用出厂色）
        hasTextColor_ = prefs.isKey(KEY_TEXT_COLOR);
        if (hasTextColor_)
            textColor_ = prefs.getUInt(KEY_TEXT_COLOR, DEFAULT_TEXT_COLOR);
        hasConditionColor_ = prefs.isKey(KEY_COND_COLOR);
        if (hasConditionColor_)
            conditionColor_ = prefs.getUInt(KEY_COND_COLOR, 0);

        // 图标绑定：csv "sun=foo,rain=bar"
        const String csv = prefs.getString(KEY_ICONS, "");
        int start = 0;
        while (start < static_cast<int>(csv.length()))
        {
            int comma = csv.indexOf(',', start);
            if (comma < 0)
                comma = csv.length();
            String pair = csv.substring(start, comma);
            pair.trim();
            const int eq = pair.indexOf('=');
            if (eq > 0)
            {
                const int idx = conditionIndex(pair.substring(0, eq));
                String iconName = pair.substring(eq + 1);
                iconName.trim();
                if (idx >= 0 && iconName.length())
                    iconFor_[idx] = iconName;
            }
            start = comma + 1;
        }
        prefs.end();
    }
    intervalMin_ = constrain(intervalMin_, MIN_INTERVAL_MIN, MAX_INTERVAL_MIN);
    hasLocation_ = (lat_ != 0.0 || lon_ != 0.0) &&
                   lat_ >= -90.0 && lat_ <= 90.0 && lon_ >= -180.0 && lon_ <= 180.0;
}

bool WeatherApp::saveConfig()
{
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, false))
        return false;
    prefs.putDouble(KEY_LAT, lat_);
    prefs.putDouble(KEY_LON, lon_);
    prefs.putBool(KEY_AUTO, autoUpdate_);
    prefs.putUShort(KEY_INTERVAL, intervalMin_);
    prefs.end();
    return true;
}

bool WeatherApp::saveColors()
{
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, false))
        return false;
    bool ok = true;
    if (hasTextColor_)
        ok = prefs.putUInt(KEY_TEXT_COLOR, textColor_) > 0 && ok;
    else
        ok = (prefs.remove(KEY_TEXT_COLOR) || true) && ok;
    if (hasConditionColor_)
        ok = prefs.putUInt(KEY_COND_COLOR, conditionColor_) > 0 && ok;
    else
        ok = (prefs.remove(KEY_COND_COLOR) || true) && ok;
    prefs.end();
    return ok;
}

bool WeatherApp::saveIcons()
{
    String csv;
    for (uint8_t i = 0; i < CONDITION_COUNT; ++i)
    {
        if (!iconFor_[i].length())
            continue;
        if (csv.length())
            csv += ',';
        csv += CONDITION_NAMES[i];
        csv += '=';
        csv += iconFor_[i];
    }

    Preferences prefs;
    if (!prefs.begin(NAMESPACE, false))
        return false;
    const bool ok = csv.length() ? (prefs.putString(KEY_ICONS, csv) > 0) : (prefs.remove(KEY_ICONS) || true);
    prefs.end();
    return ok;
}

bool WeatherApp::setConfig(double lat, double lon, int8_t autoUpdate, int16_t intervalMin)
{
    loadConfigIfNeeded();

    double newLat = lat_;
    double newLon = lon_;
    if (!std::isnan(lat) || !std::isnan(lon))
    {
        // 经纬度必须成对修改，单独改一个没有意义
        if (std::isnan(lat) || std::isnan(lon))
            return false;
        if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0)
            return false;
        newLat = lat;
        newLon = lon;
    }

    uint16_t newInterval = intervalMin_;
    if (intervalMin > 0)
    {
        if (intervalMin < MIN_INTERVAL_MIN || intervalMin > MAX_INTERVAL_MIN)
            return false;
        newInterval = static_cast<uint16_t>(intervalMin);
    }

    lat_ = newLat;
    lon_ = newLon;
    hasLocation_ = true; // 成对校验过范围，直接认为有效
    if (autoUpdate >= 0)
        autoUpdate_ = (autoUpdate != 0);
    intervalMin_ = newInterval;

    if (!saveConfig())
        return false;

    // 配置变了就尽快重新拉一次
    if (autoUpdate_)
        fetchPending_ = true;
    return true;
}

// ---------- 图标绑定 ----------

WeatherApp::IconBindResult WeatherApp::setIcon(const String &condition, const String &iconName)
{
    loadConfigIfNeeded();

    const int idx = conditionIndex(condition);
    if (idx < 0)
        return IconBindResult::NoSuchCondition;

    String name = iconName;
    name.trim();
    if (name.length() > ICON_NAME_MAX)
        return IconBindResult::NoSuchIcon;

    // 只接受真实存在的图标：上传过的文件，或内置图标名（含 weather_* 系列）
    if (name.length() && !IconStore.exists(name) && !IconData::find(name))
        return IconBindResult::NoSuchIcon;

    String previous = iconFor_[idx];
    iconFor_[idx] = name;
    if (!saveIcons())
    {
        iconFor_[idx] = previous;
        return IconBindResult::StorageError;
    }
    return IconBindResult::Ok;
}

String WeatherApp::iconFor(const String &condition) const
{
    const int idx = conditionIndex(condition);
    return idx >= 0 ? iconFor_[idx] : String();
}

// ---------- 数据 ----------

void WeatherApp::setData(float tempC, int code, const String &text, float windKmh,
                         float gustKmh, float windDirDeg)
{
    tempC_ = tempC;
    hasTemp_ = !std::isnan(tempC);
    code_ = (code >= 0 && code <= 99) ? static_cast<uint8_t>(code) : 0xFF;
    text_ = text;
    windKmh_ = windKmh;
    hasWind_ = !std::isnan(windKmh) && windKmh >= 0.0f;
    gustKmh_ = gustKmh;
    hasGust_ = !std::isnan(gustKmh) && gustKmh >= 0.0f;
    if (!std::isnan(windDirDeg) && windDirDeg >= 0.0f && windDirDeg <= 360.0f)
    {
        windDirDeg_ = static_cast<uint16_t>(lroundf(windDirDeg)) % 360;
        hasDir_ = true;
    }
    else
    {
        hasDir_ = false;
    }
    source_ = Source::Manual;
    updatedAtMs_ = millis();
}

bool WeatherApp::requestRefresh()
{
    loadConfigIfNeeded();
    if (!autoUpdate_ || !hasLocation_)
        return false;
    fetchPending_ = true;
    return true;
}

bool WeatherApp::hasData() const
{
    return source_ != Source::None;
}

// ---------- 拉取（FreeRTOS 后台任务，非阻塞主循环） ----------

void WeatherApp::ensureFetchTask()
{
    if (fetchTask_)
        return;
    // 钉在 core 0：WiFi/TLS 协议栈跑在这颗核上；Arduino loop 在 core 1，互不抢
    const BaseType_t ok = xTaskCreatePinnedToCore(
        fetchTaskThunk, "weather", FETCH_TASK_STACK, this, 1, &fetchTask_, 0);
    if (ok != pdPASS)
        fetchTask_ = nullptr;
}

void WeatherApp::fetchTaskThunk(void *param)
{
    WeatherApp *self = static_cast<WeatherApp *>(param);
    for (;;)
    {
        // 睡眠直到 tick 通知；通知计数清零，拉取期间的重复通知只补跑一次
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        self->runFetch();
    }
}

void WeatherApp::runFetch()
{
    // 任务上下文：这里随便阻塞，画面与 HTTP 服务器照常跑

    String url = F("https://api.open-meteo.com/v1/forecast?latitude=");
    url += String(lat_, 4);
    url += F("&longitude=");
    url += String(lon_, 4);
    url += F("&current=temperature_2m,weather_code,wind_speed_10m,wind_gusts_10m,wind_direction_10m");

    bool ok = false;
    float temp = 0.0f;
    float wind = NAN;
    float gust = NAN;
    float dir = NAN;
    int code = -1;
    String error;

    WiFiClientSecure client;
    client.setInsecure(); // 公共天气数据，不校验证书，省掉 CA bundle 的 flash
    HTTPClient http;
    http.setTimeout(HTTP_TIMEOUT_MS);
    // Open-Meteo 回 chunked：用 HTTP/1.0 请求让服务端一次性给完整 body（Content-Length + close），
    // 免得流式分块解析在 ESP32 上出岔子。JSON 才几百字节，无需流式。
    http.useHTTP10(true);

    if (!http.begin(client, url))
    {
        error = F("begin failed");
    }
    else
    {
        const int status = http.GET();
        if (status != HTTP_CODE_OK)
        {
            error = String(F("http ")) + status;
        }
        else
        {
            // 先整体读进 String：长度可观测、可重试，也便于把解析失败与字段缺失分开报
            const String body = http.getString();
            if (!body.length())
            {
                error = F("empty body");
            }
            else
            {
                // 响应约 370B，含 current_units 嵌套对象；1.5KB 留足余量（容量不足会报 NoMemory）
                StaticJsonDocument<1536> doc;
                const DeserializationError err = deserializeJson(doc, body);
                if (err)
                {
                    error = String(F("json:")) + err.c_str() + " len=" + body.length();
                }
                else if (!doc["current"]["temperature_2m"].is<float>())
                {
                    error = String(F("no temp field len=")) + body.length();
                }
                else
                {
                    temp = doc["current"]["temperature_2m"].as<float>();
                    code = doc["current"]["weather_code"] | -1;
                    wind = doc["current"]["wind_speed_10m"] | NAN; // 缺字段兼容：NAN
                    gust = doc["current"]["wind_gusts_10m"] | NAN;
                    dir = doc["current"]["wind_direction_10m"] | NAN;
                    ok = true;
                }
                if (!ok && DEBUG_MODE)
                    DEBUG_PRINTF("Weather body: %s", body.substring(0, 120).c_str());
            }
        }
        http.end();
    }

    // 交接：先写完所有字段，最后才置 resultReady_（单生产者单消费者）
    result_.ok = ok;
    result_.tempC = temp;
    result_.windKmh = wind;
    result_.gustKmh = gust;
    result_.windDirDeg = dir;
    result_.code = code;
    strncpy(result_.error, error.c_str(), sizeof(result_.error) - 1);
    result_.error[sizeof(result_.error) - 1] = 0;
    resultReady_ = true;
    fetchInFlight_ = false;

    if (DEBUG_MODE)
    {
        if (ok)
        {
            DEBUG_PRINTF("Weather: %.1fC code=%d", temp, code);
        }
        else
        {
            DEBUG_PRINTF("Weather fetch failed: %s", error.c_str());
        }
    }
}

void WeatherApp::applyFetchResult(uint32_t nowMs)
{
    if (result_.ok)
    {
        tempC_ = result_.tempC;
        hasTemp_ = true;
        code_ = (result_.code >= 0 && result_.code <= 99) ? static_cast<uint8_t>(result_.code) : 0xFF;
        windKmh_ = result_.windKmh;
        hasWind_ = !std::isnan(result_.windKmh) && result_.windKmh >= 0.0f;
        gustKmh_ = result_.gustKmh;
        hasGust_ = !std::isnan(result_.gustKmh) && result_.gustKmh >= 0.0f;
        if (!std::isnan(result_.windDirDeg) && result_.windDirDeg >= 0.0f &&
            result_.windDirDeg <= 360.0f)
        {
            windDirDeg_ = static_cast<uint16_t>(lroundf(result_.windDirDeg)) % 360;
            hasDir_ = true;
        }
        else
        {
            hasDir_ = false;
        }
        text_ = String(); // 自动来源不保留手动文字
        source_ = Source::Fetch;
        updatedAtMs_ = nowMs;
        lastFetchOk_ = true;
        lastError_ = String();
    }
    else
    {
        lastFetchOk_ = false;
        lastError_ = result_.error;
    }
}

void WeatherApp::onEnter(uint32_t nowMs)
{
    (void)nowMs;
    loadConfigIfNeeded();
}

bool WeatherApp::wantsFastRefresh(uint32_t nowMs) const
{
    // 只有"温度 → 状况"两页轮换时才有滑动，且只在滑动段需要平滑
    if (!hasData() || text_.length() || !hasTemp_ || code_ == 0xFF)
        return false;
    const uint32_t slot = PAGE_HOLD_MS + PAGE_SLIDE_MS;
    return (nowMs % slot) >= PAGE_HOLD_MS;
}

void WeatherApp::tick(uint32_t nowMs)
{
    loadConfigIfNeeded();

    // 先收上一轮的结果（无论是否启用自动更新，在飞的请求总要落地）
    if (resultReady_)
    {
        applyFetchResult(nowMs);
        resultReady_ = false;
    }

    if (!autoUpdate_ || !hasLocation_)
        return;
    if (WiFi.status() != WL_CONNECTED)
        return;
    if (fetchInFlight_)
        return; // 上一个还没回来，不叠加请求

    const uint32_t intervalMs = static_cast<uint32_t>(intervalMin_) * 60000UL;
    const uint32_t dueMs = lastFetchOk_ ? intervalMs : RETRY_MS;
    if (fetchPending_ || nowMs - lastFetchMs_ >= dueMs)
    {
        fetchPending_ = false;
        lastFetchMs_ = nowMs;
        ensureFetchTask();
        if (!fetchTask_)
            return; // 任务创建失败（RAM 不足），下周期再试
        fetchInFlight_ = true;
        xTaskNotifyGive(fetchTask_);
    }
}

// ---------- 渲染 ----------

WeatherApp::Glyph WeatherApp::glyphForCode(uint8_t code)
{
    switch (code)
    {
    case 0:
    case 1:
        return Glyph::Sun;
    case 2:
        return Glyph::SunCloud;
    case 3:
        return Glyph::Cloud;
    case 45:
    case 48:
        return Glyph::Fog;
    case 51: case 53: case 55: case 56: case 57:
    case 61: case 63: case 65: case 66: case 67:
    case 80: case 81: case 82:
        return Glyph::Rain;
    case 71: case 73: case 75: case 77: case 85: case 86:
        return Glyph::Snow;
    case 95: case 96: case 99:
        return Glyph::Storm;
    default:
        return Glyph::Cloud;
    }
}

uint8_t WeatherApp::glyphIndex(Glyph glyph)
{
    // Glyph::Sun..Storm 对应状况表 0..6；Unknown 归到 cloud（索引 2）
    return glyph == Glyph::Unknown ? 2 : static_cast<uint8_t>(glyph) - 1;
}

const char *WeatherApp::textForCode(uint8_t code)
{
    switch (glyphForCode(code))
    {
    case Glyph::Sun:
        return "CLEAR";
    case Glyph::SunCloud:
        return "PCLOUDY";
    case Glyph::Fog:
        return "FOG";
    case Glyph::Rain:
        return "RAIN";
    case Glyph::Snow:
        return "SNOW";
    case Glyph::Storm:
        return "STORM";
    case Glyph::Cloud:
    default:
        return "CLOUDY";
    }
}

uint32_t WeatherApp::colorForCondition(uint8_t conditionIdx)
{
    switch (conditionIdx)
    {
    case 0:
        return 0xFFB000; // sun
    case 1:
        return 0xD8C070; // suncloud
    case 3:
        return 0x7A8288; // fog
    case 4:
        return 0x4499FF; // rain
    case 5:
        return 0xE8F4FF; // snow
    case 6:
        return 0xFFDD33; // storm
    case 2:
    default:
        return 0x9AA4B0; // cloud
    }
}

void WeatherApp::drawGlyph(MatrixCanvas &canvas, Glyph glyph, int x, int y)
{
    const uint32_t *bitmap;
    switch (glyph)
    {
    case Glyph::Sun:
        bitmap = GLYPH_SUN;
        break;
    case Glyph::SunCloud:
        bitmap = GLYPH_SUN_CLOUD;
        break;
    case Glyph::Fog:
        bitmap = GLYPH_FOG;
        break;
    case Glyph::Rain:
        bitmap = GLYPH_RAIN;
        break;
    case Glyph::Snow:
        bitmap = GLYPH_SNOW;
        break;
    case Glyph::Storm:
        bitmap = GLYPH_STORM;
        break;
    case Glyph::Cloud:
    default:
        bitmap = GLYPH_CLOUD;
        break;
    }
    canvas.drawBitmap(x, y, 8, 8, bitmap, true);
}

void WeatherApp::drawConditionIcon(MatrixCanvas &canvas, Glyph glyph, uint32_t nowMs) const
{
    const String &bound = iconFor_[glyphIndex(glyph)];
    // 绑定的图标优先：NCI2 动画按自己的延时表逐帧播放；文件被删/名字失效会返回 false
    if (bound.length() && IconPlayer::draw(canvas, bound, nullptr, 0, 0, nowMs))
        return;
    drawGlyph(canvas, glyph, 0, 0);
}

uint8_t WeatherApp::buildPages(TextPage *pages) const
{
    if (text_.length())
    {
        pages[0].text = text_;
        pages[0].color = resolvedTextColor();
        return 1;
    }

    uint8_t count = 0;
    if (hasTemp_)
    {
        // 只放数字（含负号），°C 后缀由 drawTextPage 按 degree 标记合成，
        // 这样宽度计算与滑动切换都把单位当作整体一起动
        char buf[8];
        snprintf(buf, sizeof(buf), "%d", static_cast<int>(lroundf(tempC_)));
        pages[count].text = buf;
        pages[count].color = resolvedTextColor();
        pages[count].degree = true;
        ++count;
    }
    if (code_ != 0xFF)
    {
        pages[count].text = textForCode(code_);
        // 状况页默认按天气类型着色；配了 conditionColor 则整页统一用它的颜色
        pages[count].color = hasConditionColor_ ? conditionColor_
                                                : colorForCondition(glyphIndex(glyphForCode(code_)));
        ++count;
    }
    return count;
}

int WeatherApp::pageWidth(const MatrixCanvas &canvas, const TextPage &page)
{
    const int digits = page.text.length() ? canvas.smallTextWidth(page.text) : 0;
    // 温度页后缀：1 间隙 + 2 度圈 + 1 间隙 + 3 宽的 "C"
    return page.degree ? digits + 7 : digits;
}

void WeatherApp::drawTextPage(MatrixCanvas &canvas, const TextPage &page, int dy)
{
    const int left = 8;
    const int right = canvas.width() - 1;
    const int width = pageWidth(canvas, page);
    const int x = left + max(0, (right - left + 1 - width) / 2);
    const int y = 1 + dy;
    canvas.drawSmallText3x5(page.text, x, y, page.color, left, right);

    if (!page.degree)
        return;

    // ° 用 2x2 实心点阵顶对齐（这个小尺寸下比空心圈更易读），后面紧跟 "C"
    const int degX = x + canvas.smallTextWidth(page.text) + 1;
    for (int dx = 0; dx < 2; ++dx)
        for (int dyy = 0; dyy < 2; ++dyy)
            canvas.pixel(degX + dx, y + dyy, page.color);
    canvas.drawSmallText3x5(F("C"), degX + 3, y, page.color, left, right);
}

void WeatherApp::render(MatrixCanvas &canvas)
{
    canvas.clear();

    if (!hasData())
    {
        canvas.drawMarqueeSmallText3x5(F("NO DATA"), 0, canvas.width() - 1, 1, 0x332211, millis());
        return;
    }

    const uint32_t now = millis();
    const Glyph glyph = glyphForCode(code_);
    drawConditionIcon(canvas, glyph, now);

    TextPage pages[2];
    const uint8_t pageCount = buildPages(pages);

    if (pageCount == 0)
    {
        canvas.drawMarqueeSmallText3x5(F("N/A"), 8, canvas.width() - 1, 1, 0x332211, now);
        return;
    }

    if (pageCount == 1)
    {
        // 单页：放得下就居中静态，放不下退回滚动（自定义长文字）
        if (pageWidth(canvas, pages[0]) <= canvas.width() - 8)
            drawTextPage(canvas, pages[0]);
        else
            canvas.drawMarqueeSmallText3x5(pages[0].text, 8, canvas.width() - 1, 1, pages[0].color, now);
        return;
    }

    // 两页：停留 → 向上滑动切换 → 停留 → 向上滑动切换。
    // 当前页向上滑出、下一页从底部滑入；pixel() 自带 y 裁剪，滑出屏幕的行自然消失。
    const uint32_t slot = PAGE_HOLD_MS + PAGE_SLIDE_MS;
    const uint32_t t = now % (slot * 2);
    const uint8_t curPage = (t < slot) ? 0 : 1;
    const uint32_t within = t % slot;

    if (within < PAGE_HOLD_MS)
    {
        const TextPage &page = pages[curPage];
        if (!page.degree && pageWidth(canvas, page) > canvas.width() - 8)
            canvas.drawMarqueeSmallText3x5(page.text, 8, canvas.width() - 1, 1,
                                           page.color, within, true, 45, 900);
        else
            drawTextPage(canvas, page);
        return;
    }

    const int offset = static_cast<int>((within - PAGE_HOLD_MS) * SLIDE_TRAVEL / PAGE_SLIDE_MS);
    drawTextPage(canvas, pages[curPage], -offset);
    drawTextPage(canvas, pages[curPage ^ 1], SLIDE_TRAVEL - offset);
}

// ---------- 颜色设置 ----------

String WeatherApp::settingsJson() const
{
    String json = F("{");
    ColorUtil::appendJsonOrNull(json, "textColor", hasTextColor_, textColor_);
    json += ',';
    ColorUtil::appendJsonOrNull(json, "conditionColor", hasConditionColor_, conditionColor_);
    json += '}';
    return json;
}

bool WeatherApp::patchSettings(JsonObjectConst obj, String &error)
{
    loadConfigIfNeeded();

    bool newHasText = hasTextColor_, newHasCond = hasConditionColor_;
    uint32_t newText = textColor_, newCond = conditionColor_;

    for (JsonPairConst kv : obj)
    {
        const String key = kv.key().c_str();
        if (key == "textColor" || key == "conditionColor")
        {
            const bool isText = (key == "textColor");
            if (kv.value().isNull())
            {
                if (isText)
                    newHasText = false;
                else
                    newHasCond = false;
            }
            else
            {
                uint32_t rgb = 0;
                if (!ColorUtil::parse(kv.value(), rgb))
                {
                    error = key + F(" must be #RRGGBB, [r,g,b], 0xRRGGBB or null");
                    return false;
                }
                if (isText)
                {
                    newText = rgb;
                    newHasText = true;
                }
                else
                {
                    newCond = rgb;
                    newHasCond = true;
                }
            }
        }
        else
        {
            error = "unknown setting: " + key;
            return false;
        }
    }

    const bool oldHasText = hasTextColor_, oldHasCond = hasConditionColor_;
    const uint32_t oldText = textColor_, oldCond = conditionColor_;
    hasTextColor_ = newHasText;
    textColor_ = newText;
    hasConditionColor_ = newHasCond;
    conditionColor_ = newCond;
    if (!saveColors())
    {
        hasTextColor_ = oldHasText;
        textColor_ = oldText;
        hasConditionColor_ = oldHasCond;
        conditionColor_ = oldCond;
        error = F("could not persist settings");
        return false;
    }
    return true;
}

// ---------- 状态序列化 ----------

String WeatherApp::stateJson() const
{
    String json;
    json.reserve(560);
    json += F("{\"lat\":");
    json += String(lat_, 4);
    json += F(",\"lon\":");
    json += String(lon_, 4);
    json += F(",\"autoUpdate\":");
    json += autoUpdate_ ? F("true") : F("false");
    json += F(",\"intervalMin\":");
    json += intervalMin_;
    json += F(",\"temp\":");
    if (hasData() && hasTemp_)
        json += String(tempC_, 1);
    else
        json += F("null");
    json += F(",\"windKmh\":");
    if (hasData() && hasWind_)
        json += String(windKmh_, 1);
    else
        json += F("null");
    json += F(",\"gustKmh\":");
    if (hasData() && hasGust_)
        json += String(gustKmh_, 1);
    else
        json += F("null");
    json += F(",\"windDir\":");
    if (hasData() && hasDir_)
        json += windDirDeg_;
    else
        json += F("null");
    json += F(",\"code\":");
    if (hasData() && code_ != 0xFF)
        json += code_;
    else
        json += F("null");
    json += F(",\"condition\":");
    if (hasData() && code_ != 0xFF)
    {
        json += '"';
        json += textForCode(code_);
        json += '"';
    }
    else
        json += F("null");
    json += F(",\"text\":");
    if (text_.length())
    {
        json += '"';
        json += text_;
        json += '"';
    }
    else
        json += F("null");
    json += F(",\"source\":");
    switch (source_)
    {
    case Source::Manual:
        json += F("\"manual\"");
        break;
    case Source::Fetch:
        json += F("\"fetch\"");
        break;
    default:
        json += F("\"none\"");
        break;
    }
    json += F(",\"updatedAgoSec\":");
    if (hasData())
        json += (millis() - updatedAtMs_) / 1000;
    else
        json += F("null");
    json += F(",\"lastFetchOk\":");
    json += lastFetchOk_ ? F("true") : F("false");
    json += F(",\"lastError\":");
    if (lastError_.length())
    {
        json += '"';
        json += lastError_;
        json += '"';
    }
    else
        json += F("null");
    json += F(",\"colors\":");
    json += settingsJson();
    json += F(",\"icons\":{");
    for (uint8_t i = 0; i < CONDITION_COUNT; ++i)
    {
        if (i)
            json += ',';
        json += '"';
        json += CONDITION_NAMES[i];
        json += F("\":");
        if (iconFor_[i].length())
        {
            json += '"';
            json += iconFor_[i];
            json += '"';
        }
        else
            json += F("null");
    }
    json += "}}";
    return json;
}
