#include "apps/TimeApp.h"
#include "ColorUtil.h"
#include "icons/IconData.h"
#include "icons/IconPlayer.h"
#include "render/ColonBreath.h"

#include <Preferences.h>
#include <sys/time.h>
#include <WiFi.h>
#include <time.h>

namespace
{
String two(int value)
{
    value = constrain(value, 0, 99);
    String out;
    if (value < 10)
        out += '0';
    out += value;
    return out;
}
}

const char *TimeApp::name() const
{
    return "Time";
}

void TimeApp::render(MatrixCanvas &canvas)
{
    struct tm timeInfo;
    if (!getLocalTime(&timeInfo, 10))
    {
        renderWaiting(canvas, WiFi.status() == WL_CONNECTED ? "NTP" : "SETUP", 0xFF8000);
        return;
    }

    loadColorsIfNeeded();
    String text = formatTime(timeInfo);

    // 不带秒的格式用"呼吸"冒号：亮度余弦渐变（2s 一周期，峰值对齐整秒），
    // 带秒的格式秒数本身在跳，冒号保持常亮
    const int colonIdx = text.indexOf(':');
    const bool breathing = colonIdx >= 0 && format_ != Format::HHMMSS &&
                           format_ != Format::H12MMSSA;
    uint32_t colonColor = 0;
    if (breathing)
    {
        // 用真实时刻取相位（秒的奇偶 + 毫秒），保证呼吸与整秒对齐、重启不漂移
        struct timeval tv;
        gettimeofday(&tv, nullptr);
        const uint32_t phaseMs = (static_cast<uint32_t>(tv.tv_sec & 1) * 1000UL +
                                  static_cast<uint32_t>(tv.tv_usec / 1000)) % ColonBreath::PERIOD_MS;
        colonColor = ColonBreath::scaleColor(textColor(), ColonBreath::levelFor(phaseMs));
        text.setCharAt(colonIdx, ' '); // 冒号单独画，其余字符整体一色
    }

    canvas.clear();

    const uint32_t color = textColor();
    const int textWidth = canvas.smallTextWidth(text);
    int textX;
    if (textWidth <= 22)
    {
        IconPlayer::draw(canvas, "time", IconData::staticIcon(), 0, 0);
        textX = 10;
    }
    else
    {
        textX = max(0, (static_cast<int>(canvas.width()) - textWidth) / 2);
    }
    canvas.drawSmallText3x5(text, textX, 1, color);
    if (breathing)
        ColonBreath::drawColon(canvas, textX + colonIdx * 4 + 1, 1, colonColor);
}

void TimeApp::setFormat(Format format)
{
    format_ = format;
}

TimeApp::Format TimeApp::format() const
{
    return format_;
}

const char *TimeApp::formatName() const
{
    switch (format_)
    {
    case Format::HHMMSS:
        return "HH:mm:ss";
    case Format::HMM:
        return "H:mm";
    case Format::H12MMA:
        return "h:mmA";
    case Format::H12MMSSA:
        return "h:mm:ssA";
    case Format::HHMM:
    default:
        return "HH:mm";
    }
}

bool TimeApp::parseFormat(const String &name, Format &format)
{
    if (name.equalsIgnoreCase("HH:mm") || name.equalsIgnoreCase("HHMM"))
        format = Format::HHMM;
    else if (name.equalsIgnoreCase("HH:mm:ss") || name.equalsIgnoreCase("HHMMSS"))
        format = Format::HHMMSS;
    else if (name.equalsIgnoreCase("H:mm") || name.equalsIgnoreCase("HMM"))
        format = Format::HMM;
    else if (name.equalsIgnoreCase("12h") || name.equalsIgnoreCase("h:mmA") || name.equalsIgnoreCase("h:mm a") || name.equalsIgnoreCase("HMMA"))
        format = Format::H12MMA;
    else if (name.equalsIgnoreCase("h:mm:ssA") || name.equalsIgnoreCase("h:mm:ss a") || name.equalsIgnoreCase("HMMSSA"))
        format = Format::H12MMSSA;
    else if (name.equalsIgnoreCase("24h"))
        format = Format::HHMM;
    else
        return false;
    return true;
}

String TimeApp::formatTime(const tm &timeInfo) const
{
    switch (format_)
    {
    case Format::HHMMSS:
        return two(timeInfo.tm_hour) + ":" + two(timeInfo.tm_min) + ":" + two(timeInfo.tm_sec);
    case Format::HMM:
        return String(timeInfo.tm_hour) + ":" + two(timeInfo.tm_min);
    case Format::H12MMA:
    {
        int hour = timeInfo.tm_hour % 12;
        if (hour == 0)
            hour = 12;
        return String(hour) + ":" + two(timeInfo.tm_min) + (timeInfo.tm_hour >= 12 ? "P" : "A");
    }
    case Format::H12MMSSA:
    {
        int hour = timeInfo.tm_hour % 12;
        if (hour == 0)
            hour = 12;
        return String(hour) + ":" + two(timeInfo.tm_min) + ":" + two(timeInfo.tm_sec) + (timeInfo.tm_hour >= 12 ? "P" : "A");
    }
    case Format::HHMM:
    default:
        return two(timeInfo.tm_hour) + ":" + two(timeInfo.tm_min);
    }
}

void TimeApp::renderWaiting(MatrixCanvas &canvas, const String &text, uint32_t color)
{
    canvas.clear();
    const int x = max(0, (static_cast<int>(canvas.width()) - canvas.smallTextWidth(text)) / 2);
    canvas.drawSmallText3x5(text, x, 1, color);
}

// ---------- 颜色设置 ----------

void TimeApp::loadColorsIfNeeded() const
{
    if (colorsLoaded_)
        return;
    colorsLoaded_ = true;
    Preferences prefs;
    if (!prefs.begin(COLOR_NAMESPACE, true))
        return;
    if (prefs.isKey(KEY_TEXT_COLOR))
    {
        textColor_ = prefs.getUInt(KEY_TEXT_COLOR, 0xFFFFFF);
        hasTextColor_ = true;
    }
    prefs.end();
}

bool TimeApp::saveColors()
{
    Preferences prefs;
    if (!prefs.begin(COLOR_NAMESPACE, false))
        return false;
    const bool ok = hasTextColor_ ? (prefs.putUInt(KEY_TEXT_COLOR, textColor_) > 0)
                                  : (prefs.remove(KEY_TEXT_COLOR) || true);
    prefs.end();
    return ok;
}

String TimeApp::settingsJson() const
{
    loadColorsIfNeeded();
    String json = F("{");
    ColorUtil::appendJsonOrNull(json, "textColor", hasTextColor_, textColor_);
    json += '}';
    return json;
}

bool TimeApp::patchSettings(JsonObjectConst obj, String &error)
{
    loadColorsIfNeeded();

    bool changed = false;
    for (JsonPairConst kv : obj)
    {
        const String key = kv.key().c_str();
        if (key == "textColor")
        {
            if (kv.value().isNull())
            {
                hasTextColor_ = false;
            }
            else
            {
                uint32_t rgb = 0;
                if (!ColorUtil::parse(kv.value(), rgb))
                {
                    error = F("textColor must be #RRGGBB, [r,g,b] or 0xRRGGBB, or null");
                    return false;
                }
                textColor_ = rgb;
                hasTextColor_ = true;
            }
            changed = true;
        }
        else
        {
            error = "unknown setting: " + key;
            return false;
        }
    }

    if (changed && !saveColors())
    {
        error = F("could not persist settings");
        return false;
    }
    return true;
}
