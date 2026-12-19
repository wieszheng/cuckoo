#include "apps/CountdownApp.h"

#include "ColorUtil.h"
#include "icons/IconPlayer.h"

#include <Preferences.h>
#include <time.h>

const char *CountdownApp::name() const
{
    return "Countdown";
}

void CountdownApp::loadIfNeeded()
{
    if (settingsLoaded_)
        return;
    settingsLoaded_ = true;

    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, true))
        return;
    targetEpoch_ = prefs.getULong64(KEY_TARGET, 0);
    mode_ = static_cast<Mode>(prefs.getUChar(KEY_MODE, 0) == 1 ? 1 : 0);
    hasTextColor_ = prefs.isKey(KEY_TEXT_COLOR);
    if (hasTextColor_)
        textColor_ = prefs.getUInt(KEY_TEXT_COLOR, textColor_);
    prefs.end();
}

bool CountdownApp::save()
{
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, false))
        return false;
    bool ok = true;
    if (targetEpoch_)
        ok &= prefs.putULong64(KEY_TARGET, targetEpoch_) > 0;
    else
        prefs.remove(KEY_TARGET);
    ok &= prefs.putUChar(KEY_MODE, static_cast<uint8_t>(mode_)) > 0;
    if (hasTextColor_)
        ok &= prefs.putUInt(KEY_TEXT_COLOR, textColor_) > 0;
    else
        prefs.remove(KEY_TEXT_COLOR);
    prefs.end();
    return ok;
}

bool CountdownApp::parseTarget(const String &text, uint64_t &outEpoch)
{
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
    // "YYYY-MM-DD"、"YYYY-MM-DDTHH:MM"、"YYYY-MM-DD HH:MM"、"...:SS" 都接受
    const int n = sscanf(text.c_str(), "%d-%d-%d%*c%d:%d:%d",
                         &year, &month, &day, &hour, &minute, &second);
    // %*c 吃掉日期与时间之间的分隔符（T 或空格）；sscanf 按需匹配 3..6 项
    if (n < 3 || year < 2000 || year > 2099 || month < 1 || month > 12 ||
        day < 1 || day > 31 || hour < 0 || hour > 23 || minute < 0 || minute > 59 ||
        second < 0 || second > 59)
        return false;

    struct tm tmv = {};
    tmv.tm_year = year - 1900;
    tmv.tm_mon = month - 1;
    tmv.tm_mday = day;
    tmv.tm_hour = hour;
    tmv.tm_min = minute;
    tmv.tm_sec = second;
    const time_t epoch = mktime(&tmv);
    if (epoch < 0)
        return false;
    outEpoch = static_cast<uint64_t>(epoch);
    return true;
}

bool CountdownApp::setIconName(const String &name)
{
    icon_ = name;
    return true;
}

void CountdownApp::render(MatrixCanvas &canvas)
{
    loadIfNeeded();
    canvas.clear();

    String text;
    bool blink = false;

    const int64_t nowEpoch = static_cast<int64_t>(time(nullptr));
    if (targetEpoch_ == 0)
    {
        text = F("SET"); // 未设目标
    }
    else if (nowEpoch < NTP_VALID_EPOCH)
    {
        text = F("NTP"); // 目标已设但时钟未同步
    }
    else
    {
        const int64_t remaining = static_cast<int64_t>(targetEpoch_) - nowEpoch;
        if (remaining <= 0)
        {
            text = F("END"); // 到时：1Hz 闪烁
            blink = true;
        }
        else
        {
            // 向上取整：剩 0.5 天也显示 1D，到时前一格才翻 0
            uint32_t value;
            if (mode_ == Mode::Days)
                value = static_cast<uint32_t>((remaining + 86399) / 86400);
            else
                value = static_cast<uint32_t>((remaining + 3599) / 3600);
            if (value > DISPLAY_CAP)
                value = DISPLAY_CAP;
            text = String(value);
            text += (mode_ == Mode::Days) ? 'D' : 'H';
        }
    }

    if (blink && (millis() / 1000) % 2 == 1)
        text = ""; // 灭半秒

    const uint32_t color = textColor();
    const int textW = canvas.smallTextWidth(text);
    // 绑了图标：图标固定左侧 8px，数字在**剩余的 24px（x=8..31）里居中**；
    // 没绑（或图标解析不到）：数字按整屏 32px 居中
    int textX = max(0, (static_cast<int>(canvas.width()) - textW) / 2);
    if (icon_.length() && IconPlayer::draw(canvas, icon_, nullptr, 0, 0))
        textX = 8 + max(0, (static_cast<int>(canvas.width()) - 8 - textW) / 2);
    canvas.drawSmallText3x5(text, textX, 1, color);
}

String CountdownApp::settingsJson() const
{
    const_cast<CountdownApp *>(this)->loadIfNeeded();

    String json;
    json.reserve(160);
    json += '{';
    json += F("\"target\":");
    if (targetEpoch_)
    {
        struct tm tmv;
        const time_t t = static_cast<time_t>(targetEpoch_);
        localtime_r(&t, &tmv);
        char buf[20];
        strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M", &tmv);
        json += '"';
        json += buf;
        json += '"';
    }
    else
    {
        json += F("null");
    }
    json += F(",\"mode\":\"");
    json += (mode_ == Mode::Days) ? F("days") : F("hours");
    json += F("\",");
    ColorUtil::appendJsonOrNull(json, "textColor", hasTextColor_, textColor_);

    // 顺带暴露实时状态，前端不用自己算
    json += F(",\"remainingSec\":");
    const int64_t nowEpoch = static_cast<int64_t>(time(nullptr));
    if (targetEpoch_ && nowEpoch >= NTP_VALID_EPOCH)
    {
        const int64_t remaining = static_cast<int64_t>(targetEpoch_) - nowEpoch;
        json += static_cast<long long>(remaining > 0 ? remaining : 0);
    }
    else
    {
        json += F("null");
    }
    json += '}';
    return json;
}

bool CountdownApp::patchSettings(JsonObjectConst obj, String &error)
{
    loadIfNeeded();

    // 先整体校验再写入，避免"改了一半"
    uint64_t newTarget = targetEpoch_;
    Mode newMode = mode_;
    bool newHasColor = hasTextColor_;
    uint32_t newColor = textColor_;
    bool changed = false;

    for (JsonPairConst kv : obj)
    {
        const char *key = kv.key().c_str();
        if (strcmp(key, "target") == 0)
        {
            if (kv.value().isNull())
            {
                newTarget = 0; // null = 清除目标
            }
            else if (kv.value().is<const char *>())
            {
                uint64_t epoch;
                if (!parseTarget(kv.value().as<String>(), epoch))
                {
                    error = F("target must be \"YYYY-MM-DD\" or \"YYYY-MM-DDTHH:MM[:SS]\" (local time), or null");
                    return false;
                }
                newTarget = epoch;
            }
            else
            {
                error = F("target must be string or null");
                return false;
            }
            changed = true;
        }
        else if (strcmp(key, "mode") == 0)
        {
            const char *m = kv.value().as<const char *>();
            if (!m || (strcasecmp(m, "days") != 0 && strcasecmp(m, "hours") != 0))
            {
                error = F("mode must be \"days\" or \"hours\"");
                return false;
            }
            newMode = strcasecmp(m, "hours") == 0 ? Mode::Hours : Mode::Days;
            changed = true;
        }
        else if (strcmp(key, "textColor") == 0)
        {
            if (kv.value().isNull())
            {
                newHasColor = false; // null = 清除覆盖回全局色
            }
            else
            {
                uint32_t rgb;
                if (!ColorUtil::parse(kv.value(), rgb))
                {
                    error = F("textColor must be #RRGGBB, [r,g,b], 0xRRGGBB or null");
                    return false;
                }
                newHasColor = true;
                newColor = rgb;
            }
            changed = true;
        }
        else
        {
            error = String(F("unknown setting: ")) + key;
            return false;
        }
    }

    if (!changed)
        return true;

    targetEpoch_ = newTarget;
    mode_ = newMode;
    hasTextColor_ = newHasColor;
    textColor_ = newColor;
    if (!save())
    {
        error = F("storage write failed");
        return false;
    }
    return true;
}
