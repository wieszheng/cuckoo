#ifndef COLORUTIL_H
#define COLORUTIL_H

#include <Arduino.h>
#include <ArduinoJson.h>

// 统一的颜色解析/格式化，API 层与各 app 的设置通道共用。
// 接受三种写法："#RRGGBB" / "RRGGBB"、[r,g,b]、十进制数字。
namespace ColorUtil
{

inline bool parseHex(const String &value, uint32_t &out)
{
    String s = value;
    s.trim();
    if (s.startsWith("#"))
        s.remove(0, 1);
    if (s.length() != 6)
        return false;

    uint32_t color = 0;
    for (uint8_t i = 0; i < 6; ++i)
    {
        const char c = s[i];
        uint8_t v;
        if (c >= '0' && c <= '9')
            v = c - '0';
        else if (c >= 'a' && c <= 'f')
            v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            v = c - 'A' + 10;
        else
            return false;
        color = (color << 4) | v;
    }
    out = color;
    return true;
}

// JsonVariant → 0xRRGGBB。null 也算失败（"清除覆盖"由调用方自己判断 isNull）。
inline bool parse(JsonVariantConst value, uint32_t &out)
{
    if (value.is<const char *>())
        return parseHex(value.as<String>(), out);
    if (value.is<JsonArrayConst>())
    {
        JsonArrayConst a = value.as<JsonArrayConst>();
        if (a.size() < 3 || !a[0].is<int>() || !a[1].is<int>() || !a[2].is<int>())
            return false;
        const int r = a[0].as<int>(), g = a[1].as<int>(), b = a[2].as<int>();
        if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255)
            return false;
        out = (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
        return true;
    }
    if (value.is<unsigned long>() || value.is<long>())
    {
        const uint32_t v = value.as<uint32_t>();
        if (v > 0xFFFFFF)
            return false;
        out = v;
        return true;
    }
    return false;
}

// 0xRRGGBB → "#RRGGBB"（大写）
inline String format(uint32_t color)
{
    char buf[8];
    snprintf(buf, sizeof(buf), "#%06lX", static_cast<unsigned long>(color & 0xFFFFFF));
    return String(buf);
}

// 追加到 JSON 串："key":"#RRGGBB" 或 "key":null（hasValue=false 时）
inline void appendJsonOrNull(String &json, const char *key, bool hasValue, uint32_t color)
{
    json += '"';
    json += key;
    json += F("\":");
    if (!hasValue)
    {
        json += F("null");
        return;
    }
    json += '"';
    json += format(color);
    json += '"';
}

} // namespace ColorUtil

#endif
