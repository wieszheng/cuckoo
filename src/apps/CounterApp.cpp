#include "apps/CounterApp.h"
#include "ColorUtil.h"

#include <Preferences.h>
#include <cstdio>
#include <cstring>

namespace
{
constexpr const char *NAMESPACE = "counter";
constexpr const char *KEY_VALUE = "value";
constexpr const char *KEY_TEXT_COLOR = "textCol";
}

const char *CounterApp::name() const
{
    return "Counter";
}

void CounterApp::loadIfNeeded()
{
    if (loaded_)
        return;
    loaded_ = true;
    Preferences prefs;
    if (prefs.begin(NAMESPACE, true))
    {
        value_ = prefs.getInt(KEY_VALUE, 0);
        prefs.end();
    }
    value_ = constrain(value_, MIN_VALUE, MAX_VALUE);
}

void CounterApp::flushIfDirty(uint32_t nowMs, bool force)
{
    if (!dirty_)
        return;
    if (!force && (nowMs - lastChangeMs_ < SAVE_DEBOUNCE_MS))
        return;

    Preferences prefs;
    if (prefs.begin(NAMESPACE, false))
    {
        prefs.putInt(KEY_VALUE, value_);
        prefs.end();
    }
    dirty_ = false;
}

void CounterApp::onEnter(uint32_t nowMs)
{
    (void)nowMs;
    loadIfNeeded();
}

void CounterApp::onExit(uint32_t nowMs)
{
    // 切走立即落盘：用户改完数值马上切页时不用等防抖
    flushIfDirty(nowMs, true);
}

void CounterApp::tick(uint32_t nowMs)
{
    // 后台也要有机会落盘（改完数值后 app 被禁用/自动轮换走了）
    flushIfDirty(nowMs, false);
}

bool CounterApp::onButton(ButtonEvent event, uint32_t nowMs)
{
    int32_t delta;
    switch (event)
    {
    case ButtonEvent::LeftShort:
        delta = -1;
        break;
    case ButtonEvent::RightShort:
        delta = 1;
        break;
    case ButtonEvent::LeftLong:
        delta = -10;
        break;
    case ButtonEvent::RightLong:
        delta = 10;
        break;
    default:
        // Select 留给全局动作（电源/回主页），不拦
        return false;
    }

    const int32_t next = constrain(value_ + delta, MIN_VALUE, MAX_VALUE);
    if (next != value_)
    {
        value_ = next;
        dirty_ = true;
        lastChangeMs_ = nowMs;
    }
    // 到达边界也消费：在计数器页按左右键不应该把应用切走
    return true;
}

void CounterApp::render(MatrixCanvas &canvas)
{
    loadColorsIfNeeded();
    canvas.clear();

    char buf[6];
    snprintf(buf, sizeof(buf), "%ld", static_cast<long>(value_));
    const uint8_t digits = static_cast<uint8_t>(strlen(buf));
    // 4x7 数字 + 1px 间隔，整体水平居中
    const int width = digits * 4 + (digits - 1);
    const int x = max(0, (static_cast<int>(canvas.width()) - width) / 2);
    for (uint8_t i = 0; i < digits; ++i)
        canvas.drawDigit4x7(static_cast<uint8_t>(buf[i] - '0'), x + i * 5, 0, textColor_);
}

// ---------- 颜色设置 ----------

void CounterApp::loadColorsIfNeeded() const
{
    if (colorsLoaded_)
        return;
    colorsLoaded_ = true;
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, true))
        return;
    textColor_ = prefs.getUInt(KEY_TEXT_COLOR, DEFAULT_TEXT_COLOR);
    prefs.end();
}

bool CounterApp::saveColors()
{
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, false))
        return false;
    const bool ok = prefs.putUInt(KEY_TEXT_COLOR, textColor_) > 0;
    prefs.end();
    return ok;
}

String CounterApp::settingsJson() const
{
    loadColorsIfNeeded();
    String json = F("{");
    ColorUtil::appendJsonOrNull(json, "textColor", true, textColor_);
    json += '}';
    return json;
}

bool CounterApp::patchSettings(JsonObjectConst obj, String &error)
{
    loadColorsIfNeeded();
    uint32_t next = textColor_;
    for (JsonPairConst kv : obj)
    {
        const String key = kv.key().c_str();
        if (key != "textColor")
        {
            error = "unknown setting: " + key;
            return false;
        }
        if (kv.value().isNull())
            next = DEFAULT_TEXT_COLOR;
        else if (!ColorUtil::parse(kv.value(), next))
        {
            error = F("textColor must be #RRGGBB, [r,g,b], 0xRRGGBB or null");
            return false;
        }
    }
    textColor_ = next;
    if (!saveColors())
    {
        error = F("could not persist settings");
        return false;
    }
    return true;
}
