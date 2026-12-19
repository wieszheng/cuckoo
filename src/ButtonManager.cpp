#include "ButtonManager.h"
#include "DisplayManager.h"
#include "ServerManager.h"
#include "Globals.h"
#include "Input.h"

namespace
{
constexpr uint8_t PIN_LEFT = 27;
constexpr uint8_t PIN_SELECT = 14;
constexpr uint8_t PIN_RIGHT = 12;
constexpr uint16_t DEBOUNCE_MS = 35;
constexpr uint16_t LONG_PRESS_MS = 1000;
constexpr uint16_t COMBO_RESET_MS = 3000;

struct Button
{
    explicit Button(uint8_t buttonPin) : pin(buttonPin) {}

    uint8_t pin = 0;
    bool stablePressed = false;
    bool lastReadingPressed = false;
    bool longPressFired = false;
    uint32_t lastChangeMs = 0;
    uint32_t pressedAtMs = 0;
};

Button leftButton{PIN_LEFT};
Button selectButton{PIN_SELECT};
Button rightButton{PIN_RIGHT};
bool comboResetFired = false;

bool readPressed(uint8_t pin)
{
    // Buttons are wired from GPIO to GND, using INPUT_PULLUP.
    return digitalRead(pin) == LOW;
}

// 按键本身只识别"哪个键、短按还是长按"，具体动作由 DisplayManager.handleButton 分发：
// 通知优先 → 当前应用消费 → 全局默认动作。这样新增应用想接管按键时不用改这里。
void onShortPress(Button &button)
{
    if (comboResetFired)
        return;

    if (button.pin == PIN_LEFT)
        DisplayManager.handleButton(ButtonEvent::LeftShort);
    else if (button.pin == PIN_RIGHT)
        DisplayManager.handleButton(ButtonEvent::RightShort);
    else if (button.pin == PIN_SELECT)
        DisplayManager.handleButton(ButtonEvent::SelectShort);
}

void onLongPress(Button &button)
{
    if (comboResetFired)
        return;

    if (button.pin == PIN_LEFT)
        DisplayManager.handleButton(ButtonEvent::LeftLong);
    else if (button.pin == PIN_RIGHT)
        DisplayManager.handleButton(ButtonEvent::RightLong);
    else if (button.pin == PIN_SELECT)
        DisplayManager.handleButton(ButtonEvent::SelectLong);
}

void tickButton(Button &button)
{
    const uint32_t now = millis();
    const bool readingPressed = readPressed(button.pin);

    if (readingPressed != button.lastReadingPressed)
    {
        button.lastReadingPressed = readingPressed;
        button.lastChangeMs = now;
    }

    if (now - button.lastChangeMs < DEBOUNCE_MS)
        return;

    if (readingPressed != button.stablePressed)
    {
        button.stablePressed = readingPressed;
        if (button.stablePressed)
        {
            button.pressedAtMs = now;
            button.longPressFired = false;
        }
        else
        {
            if (!button.longPressFired)
                onShortPress(button);
        }
    }

    if (button.stablePressed && !button.longPressFired && now - button.pressedAtMs >= LONG_PRESS_MS)
    {
        button.longPressFired = true;
        onLongPress(button);
    }
}
}

ButtonManager_ &ButtonManager_::getInstance()
{
    static ButtonManager_ instance;
    return instance;
}

ButtonManager_ &ButtonManager = ButtonManager.getInstance();

void ButtonManager_::setup()
{
    pinMode(PIN_LEFT, INPUT_PULLUP);
    pinMode(PIN_SELECT, INPUT_PULLUP);
    pinMode(PIN_RIGHT, INPUT_PULLUP);

    leftButton.lastReadingPressed = readPressed(PIN_LEFT);
    selectButton.lastReadingPressed = readPressed(PIN_SELECT);
    rightButton.lastReadingPressed = readPressed(PIN_RIGHT);

    if (DEBUG_MODE)
        DEBUG_PRINTLN(F("ButtonManager ready"));
}

void ButtonManager_::tick()
{
    const uint32_t now = millis();

    tickButton(leftButton);
    tickButton(selectButton);
    tickButton(rightButton);

    // 左右两键同时按住 3 秒：重置 WiFi 并重启进入配网
    if (leftButton.stablePressed && rightButton.stablePressed)
    {
        const uint32_t comboStart = max(leftButton.pressedAtMs, rightButton.pressedAtMs);
        if (!comboResetFired && (now - comboStart >= COMBO_RESET_MS))
        {
            comboResetFired = true;
            if (DEBUG_MODE)
                DEBUG_PRINTLN(F("Combo press: Erasing WiFi and restarting..."));
            DisplayManager.showBootMessage("RST");
            delay(1000);
            ServerManager.erase();
        }
    }
    else
    {
        comboResetFired = false;
    }
}
