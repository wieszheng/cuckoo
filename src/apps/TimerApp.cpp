#include "TimerApp.h"

#include "ColorUtil.h"
#include "NotificationManager.h"
#include "render/ColonBreath.h"

#include <Preferences.h>
#include <cstdio>
#include <cstring>

namespace
{
constexpr const char *NAMESPACE = "timer";
constexpr const char *KEY_MINUTES = "minutes";
constexpr const char *KEY_TEXT_COLOR = "textCol"; // NVS 键最长 15 字符
}

const char *TimerApp::name() const
{
    return "Timer";
}

void TimerApp::loadIfNeeded()
{
    if (settingsLoaded_)
        return;
    settingsLoaded_ = true;

    Preferences prefs;
    if (!prefs.begin(NAMESPACE, true))
        return;
    setMinutes_ = prefs.getUChar(KEY_MINUTES, setMinutes_);
    if (setMinutes_ < MIN_MINUTES || setMinutes_ > MAX_MINUTES)
        setMinutes_ = 5;
    textColor_ = prefs.getUInt(KEY_TEXT_COLOR, DEFAULT_TEXT_COLOR);
    prefs.end();
}

bool TimerApp::saveSetMinutes()
{
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, false))
        return false;
    const bool ok = prefs.putUChar(KEY_MINUTES, setMinutes_) > 0;
    prefs.end();
    return ok;
}

bool TimerApp::saveColor()
{
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, false))
        return false;
    const bool ok = prefs.putUInt(KEY_TEXT_COLOR, textColor_) > 0;
    prefs.end();
    return ok;
}

void TimerApp::start(uint32_t nowMs)
{
    remainingMs_ = static_cast<uint32_t>(setMinutes_) * 60000UL;
    endMs_ = nowMs + remainingMs_;
    state_ = State::Run;
    saveSetMinutes(); // 记住这次的设定，下次打开直接沿用
}

void TimerApp::cancel()
{
    state_ = State::Idle;
}

void TimerApp::fire(uint32_t nowMs)
{
    (void)nowMs;
    state_ = State::Idle;
    // hold 通知：常驻屏幕直到 SELECT 关闭（按键分发里通知优先于 app）
    String error;
    NotificationManager.notify(
        "{\"text\":\"TIME UP\",\"hold\":true,\"textColor\":\"#FF6600\"}", error);
}

void TimerApp::tick(uint32_t nowMs)
{
    loadIfNeeded();
    if (state_ == State::Run && static_cast<int32_t>(nowMs - endMs_) >= 0)
        fire(nowMs);
}

bool TimerApp::onButton(ButtonEvent event, uint32_t nowMs)
{
    loadIfNeeded();

    switch (state_)
    {
    case State::Idle:
    {
        int delta = 0;
        if (event == ButtonEvent::LeftShort)
            delta = -1;
        else if (event == ButtonEvent::LeftLong)
            delta = -10;
        else if (event == ButtonEvent::RightShort)
            delta = 1;
        else if (event == ButtonEvent::RightLong)
            delta = 10;
        else if (event == ButtonEvent::SelectShort)
        {
            start(nowMs);
            return true;
        }
        else
            return false; // SelectLong 不消费，留给全局（回 Time）

        int v = static_cast<int>(setMinutes_) + delta;
        if (v < MIN_MINUTES)
            v = MIN_MINUTES;
        if (v > MAX_MINUTES)
            v = MAX_MINUTES;
        setMinutes_ = static_cast<uint8_t>(v);
        return true;
    }

    case State::Run:
    case State::Pause:
        if (event == ButtonEvent::SelectShort)
        {
            if (state_ == State::Run)
            {
                remainingMs_ = endMs_ - nowMs;
                pauseFrame_ = (nowMs / FRAME_MS) % FRAME_COUNT; // 沙漏冻结在这一帧
                state_ = State::Pause;
            }
            else
            {
                endMs_ = nowMs + remainingMs_;
                state_ = State::Run;
            }
            return true;
        }
        if (event == ButtonEvent::SelectLong)
        {
            cancel();
            return true;
        }
        // 钉页期间把其余键也消费掉：左右键不会误切走
        return true;
    }
    return false;
}

void TimerApp::drawTime(MatrixCanvas &canvas, uint32_t totalSeconds, uint8_t colonLevel) const
{
    char buf[6]; // "MM:SS"，最大 99:59；冒号位先写空格，再单独按亮度补画
    const uint32_t minutes = totalSeconds / 60;
    const uint32_t seconds = totalSeconds % 60;
    snprintf(buf, sizeof(buf), "%02u %02u", static_cast<unsigned>(minutes),
             static_cast<unsigned>(seconds));

    // 左侧 8px 让给沙漏，文字在剩下的 24px 里居中
    const String text(buf);
    const int x = 8 + max(0, (static_cast<int>(canvas.width()) - 8 -
                              canvas.smallTextWidth(text)) / 2);
    canvas.drawSmallText3x5(text, x, 1, textColor_);
    // 冒号在 buf 里是第 2 个字符，中间列像素 = x + 2*4 + 1
    ColonBreath::drawColon(canvas, x + 2 * 4 + 1, 1,
                           ColonBreath::scaleColor(textColor_, colonLevel));
}

void TimerApp::drawHourglass(MatrixCanvas &canvas, uint8_t frame) const
{
    // 5px 宽沙漏（bit0 = 沙漏左缘），外框固定、沙位逐帧变化。
    // 帧序列解码自用户提供的 NCI 动画（71440）：上室沙逐行消减 →
    // 沙粒穿过中颈 → 下室堆满，8 帧一个漏沙循环
    static const uint8_t GLASS[8] = {0x1F, 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x1F};
    static const uint8_t SAND[FRAME_COUNT][8] = {
        {0x00, 0x0E, 0x0E, 0x04, 0x00, 0x00, 0x00, 0x00}, // 0 满沙
        {0x00, 0x06, 0x0E, 0x04, 0x00, 0x04, 0x00, 0x00}, // 1 顶部开始消减，沙粒下落
        {0x00, 0x02, 0x0E, 0x04, 0x00, 0x02, 0x00, 0x00}, // 2
        {0x00, 0x00, 0x0E, 0x04, 0x00, 0x02, 0x00, 0x00}, // 3 顶行空
        {0x00, 0x00, 0x0C, 0x04, 0x00, 0x02, 0x06, 0x00}, // 4 下室起堆
        {0x00, 0x00, 0x08, 0x04, 0x00, 0x02, 0x06, 0x00}, // 5
        {0x00, 0x00, 0x00, 0x04, 0x00, 0x02, 0x0E, 0x00}, // 6 上室空
        {0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x0E, 0x00}, // 7 漏完
    };

    if (frame >= FRAME_COUNT)
        frame = FRAME_COUNT - 1;
    // 沙漏 5px 宽，在左侧 8px 区域里居中（x 偏移 1）
    for (uint8_t y = 0; y < 8; ++y)
        for (uint8_t x = 0; x < 5; ++x)
        {
            if (SAND[frame][y] & (1 << x))
                canvas.pixel(x + 1, y, SAND_COLOR);
            else if (GLASS[y] & (1 << x))
                canvas.pixel(x + 1, y, GLASS_COLOR);
        }
}

void TimerApp::render(MatrixCanvas &canvas)
{
    loadIfNeeded();
    canvas.clear();

    switch (state_)
    {
    case State::Idle:
        // 满沙帧 + 设定值 "MM:00"，静态
        drawHourglass(canvas, 0);
        drawTime(canvas, setMinutes_ * 60, 255);
        break;

    case State::Run:
    {
        const uint32_t now = millis();
        const uint32_t remainingMs = now < endMs_ ? endMs_ - now : 0;
        // 向上取整到秒：剩 0.4s 时显示 00:01，到点帧正好 00:00
        const uint32_t remainingSec = (remainingMs + 999) / 1000;
        // 沙漏按 333ms 一帧循环漏沙（装饰性；精确剩余看数字）
        drawHourglass(canvas, (now / FRAME_MS) % FRAME_COUNT);
        // 冒号呼吸表示在走：相位锁到剩余时长，峰值对齐整秒剩余（2s 一周期）
        drawTime(canvas, remainingSec,
                 ColonBreath::levelFor(remainingMs % ColonBreath::PERIOD_MS));
        break;
    }

    case State::Pause:
    {
        const uint32_t now = millis();
        // 沙漏冻结在暂停那一刻的帧 + 整字闪烁（700ms 亮 / 300ms 灭）提示已暂停
        drawHourglass(canvas, pauseFrame_);
        if ((now % 1000) < 700)
            drawTime(canvas, (remainingMs_ + 999) / 1000, 255);
        break;
    }
    }
}

String TimerApp::settingsJson() const
{
    const_cast<TimerApp *>(this)->loadIfNeeded();
    String json = "{\"textColor\":";
    json += ColorUtil::format(textColor_);
    json += '}';
    return json;
}

bool TimerApp::patchSettings(JsonObjectConst obj, String &error)
{
    loadIfNeeded();

    // 先整体校验再写入，避免"改了一半"
    uint32_t newColor = textColor_;
    bool colorSeen = false;

    for (JsonPairConst kv : obj)
    {
        const char *key = kv.key().c_str();
        if (strcmp(key, "textColor") == 0)
        {
            uint32_t rgb;
            if (!ColorUtil::parse(kv.value(), rgb))
            {
                error = "textColor must be #RRGGBB, [r,g,b], 0xRRGGBB or null";
                return false;
            }
            // null = 清除覆盖回出厂色
            newColor = kv.value().isNull() ? DEFAULT_TEXT_COLOR : rgb;
            colorSeen = true;
        }
        else
        {
            error = String("unknown setting: ") + key;
            return false;
        }
    }

    if (colorSeen && newColor != textColor_)
    {
        textColor_ = newColor;
        if (!saveColor())
        {
            error = "storage write failed";
            return false;
        }
    }
    return true;
}
