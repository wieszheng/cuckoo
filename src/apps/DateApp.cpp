#include "apps/DateApp.h"
#include "ColorUtil.h"
#include "icons/IconData.h"
#include "icons/IconPlayer.h"

#include <Preferences.h>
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

const char *DateApp::name() const
{
    return "Date";
}

void DateApp::render(MatrixCanvas &canvas)
{
    struct tm timeInfo;
    if (!getLocalTime(&timeInfo, 10))
    {
        renderWaiting(canvas);
        return;
    }

    loadColorsIfNeeded();
    canvas.clear();
    const uint32_t color = textColor_;

    String dateText = formatDate(timeInfo);
    const int dateWidth = canvas.smallTextWidth(dateText);
    const bool fitsWithIcon = dateWidth <= 22;

    if (fitsWithIcon)
    {
        IconPlayer::draw(canvas, "date", IconData::gifIcon(), 0, 0);
        // 右侧区域 [8, 31] 共 24 像素宽
        const int x = 8 + max(0, (24 - dateWidth) / 2);
        canvas.drawMarqueeSmallText3x5(dateText, 8, 31, 1, color, millis());
    }
    else
    {
        const int x = max(0, (static_cast<int>(canvas.width()) - dateWidth) / 2);
        canvas.drawMarqueeSmallText3x5(dateText, 0, canvas.width() - 1, 1, color, millis());
    }

    // 底部星期指示条：每天占两个灯珠，日期之间间隔一个灯珠
    if (showWeekday_)
    {
        // tm_wday: 0=Sun, 1=Mon, ..., 6=Sat
        // 转换为以周一为起始点: Mon=0, ..., Sun=6
        const int currentDayIdx = (timeInfo.tm_wday + 6) % 7;
        const int indicatorWidth = 20;
        const int startX = fitsWithIcon
                               ? 8 + (24 - indicatorWidth) / 2
                               : max(0, (static_cast<int>(canvas.width()) - indicatorWidth) / 2);

        for (int i = 0; i < 7; ++i)
        {
            // i: 0=Mon .. 6=Sun；周末判定跟着索引走（周六、周日两天）
            const bool weekend = (i >= 5);
            const bool today = (i == currentDayIdx);
            const uint32_t dotColor = weekend
                                          ? (today ? weekendActiveColor_ : weekendInactiveColor_)
                                          : (today ? weekdayActiveColor_ : weekdayInactiveColor_);
            canvas.pixel(startX + i * 3, 7, dotColor);
            canvas.pixel(startX + i * 3 + 1, 7, dotColor);
        }
    }
}

void DateApp::setFormat(Format format)
{
    format_ = format;
}

DateApp::Format DateApp::format() const
{
    return format_;
}

const char *DateApp::formatName() const
{
    switch (format_)
    {
    case Format::DDMM:
        return "DD.MM";
    case Format::YYMMDD:
        return "YY-MM-DD";
    case Format::MMDD_SLASH:
        return "MM/DD";
    case Format::MMDD:
    default:
        return "MM-DD";
    }
}

bool DateApp::parseFormat(const String &name, Format &format)
{
    if (name.equalsIgnoreCase("MM-DD") || name.equalsIgnoreCase("MMDD"))
        format = Format::MMDD;
    else if (name.equalsIgnoreCase("DD.MM") || name.equalsIgnoreCase("DDMM"))
        format = Format::DDMM;
    else if (name.equalsIgnoreCase("YY-MM-DD") || name.equalsIgnoreCase("YYMMDD"))
        format = Format::YYMMDD;
    else if (name.equalsIgnoreCase("MM/DD") || name.equalsIgnoreCase("MMDD_SLASH"))
        format = Format::MMDD_SLASH;
    else
        return false;
    return true;
}

void DateApp::setShowWeekday(bool show)
{
    showWeekday_ = show;
}

bool DateApp::showWeekday() const
{
    return showWeekday_;
}

String DateApp::formatDate(const tm &timeInfo) const
{
    const int year = (timeInfo.tm_year + 1900) % 100;
    const int month = timeInfo.tm_mon + 1;
    const int day = timeInfo.tm_mday;

    switch (format_)
    {
    case Format::DDMM:
        return two(day) + "." + two(month);
    case Format::YYMMDD:
        return two(year) + "-" + two(month) + "-" + two(day);
    case Format::MMDD_SLASH:
        return two(month) + "/" + two(day);
    case Format::MMDD:
    default:
        return two(month) + "-" + two(day);
    }
}

const char *DateApp::weekdayName(uint8_t wday) const
{
    static const char *const names[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
    return names[wday % 7];
}

void DateApp::renderWaiting(MatrixCanvas &canvas)
{
    canvas.clear();
    const String text = "DATE";
    const int x = max(0, (static_cast<int>(canvas.width()) - canvas.smallTextWidth(text)) / 2);
    canvas.drawSmallText3x5(text, x, 1, textColor_);
}

// ---------- 颜色设置 ----------

void DateApp::loadColorsIfNeeded() const
{
    if (colorsLoaded_)
        return;
    colorsLoaded_ = true;
    Preferences prefs;
    if (!prefs.begin(COLOR_NAMESPACE, true))
        return;
    textColor_ = prefs.getUInt(KEY_TEXT_COLOR, DEFAULT_TEXT_COLOR);
    weekdayActiveColor_ = prefs.getUInt(KEY_WD_ACT, DEFAULT_WD_ACTIVE);
    weekdayInactiveColor_ = prefs.getUInt(KEY_WD_INACT, DEFAULT_WD_INACTIVE);
    weekendActiveColor_ = prefs.getUInt(KEY_WD_END_ACT, DEFAULT_WD_ACTIVE);
    weekendInactiveColor_ = prefs.getUInt(KEY_WD_END_INACT, DEFAULT_WD_INACTIVE);
    prefs.end();
}

bool DateApp::saveColors()
{
    Preferences prefs;
    if (!prefs.begin(COLOR_NAMESPACE, false))
        return false;
    prefs.putUInt(KEY_TEXT_COLOR, textColor_);
    prefs.putUInt(KEY_WD_ACT, weekdayActiveColor_);
    prefs.putUInt(KEY_WD_INACT, weekdayInactiveColor_);
    prefs.putUInt(KEY_WD_END_ACT, weekendActiveColor_);
    prefs.putUInt(KEY_WD_END_INACT, weekendInactiveColor_);
    prefs.end();
    return true;
}

String DateApp::settingsJson() const
{
    loadColorsIfNeeded();
    String json = F("{");
    ColorUtil::appendJsonOrNull(json, "textColor", true, textColor_);
    json += ',';
    ColorUtil::appendJsonOrNull(json, "weekdayActiveColor", true, weekdayActiveColor_);
    json += ',';
    ColorUtil::appendJsonOrNull(json, "weekdayInactiveColor", true, weekdayInactiveColor_);
    json += ',';
    ColorUtil::appendJsonOrNull(json, "weekendActiveColor", true, weekendActiveColor_);
    json += ',';
    ColorUtil::appendJsonOrNull(json, "weekendInactiveColor", true, weekendInactiveColor_);
    json += '}';
    return json;
}

bool DateApp::patchSettings(JsonObjectConst obj, String &error)
{
    loadColorsIfNeeded();

    // 先整体校验再写入，避免"改了一半"
    struct Entry
    {
        const char *key;
        uint32_t *target;
    };
    const Entry entries[] = {
        {"textColor", &textColor_},
        {"weekdayActiveColor", &weekdayActiveColor_},
        {"weekdayInactiveColor", &weekdayInactiveColor_},
        {"weekendActiveColor", &weekendActiveColor_},
        {"weekendInactiveColor", &weekendInactiveColor_},
    };

    uint32_t staged[5];
    bool present[5] = {false};
    for (JsonPairConst kv : obj)
    {
        const String key = kv.key().c_str();
        bool matched = false;
        for (uint8_t i = 0; i < 5; ++i)
        {
            if (key != entries[i].key)
                continue;
            matched = true;
            uint32_t rgb = 0;
            if (kv.value().isNull())
            {
                // null = 回到出厂色
                switch (i)
                {
                case 0: staged[i] = DEFAULT_TEXT_COLOR; break;
                case 1: staged[i] = DEFAULT_WD_ACTIVE; break;
                case 2: staged[i] = DEFAULT_WD_INACTIVE; break;
                case 3: staged[i] = DEFAULT_WD_ACTIVE; break;
                default: staged[i] = DEFAULT_WD_INACTIVE; break;
                }
            }
            else if (ColorUtil::parse(kv.value(), rgb))
            {
                staged[i] = rgb;
            }
            else
            {
                error = String(entries[i].key) + " must be #RRGGBB, [r,g,b], 0xRRGGBB or null";
                return false;
            }
            present[i] = true;
            break;
        }
        if (!matched)
        {
            error = "unknown setting: " + key;
            return false;
        }
    }

    for (uint8_t i = 0; i < 5; ++i)
        if (present[i])
            *entries[i].target = staged[i];

    if (!saveColors())
    {
        error = F("could not persist settings");
        return false;
    }
    return true;
}

void DateApp::drawTwoDigits(MatrixCanvas &canvas, int value, int x, uint32_t color)
{
    value = constrain(value, 0, 99);
    canvas.drawDigit4x7(static_cast<uint8_t>(value / 10), x, 0, color);
    canvas.drawDigit4x7(static_cast<uint8_t>(value % 10), x + 5, 0, color);
}
