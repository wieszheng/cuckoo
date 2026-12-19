#ifndef INPUT_H
#define INPUT_H

#include <Arduino.h>

// 物理按键事件。ButtonManager 只负责去抖/长短按识别并发事件，
// 事件的消费顺序（通知 → 当前 app → 全局默认动作）由 DisplayManager 决定。
enum class ButtonEvent : uint8_t
{
    LeftShort = 0,
    RightShort = 1,
    SelectShort = 2,
    LeftLong = 3,
    RightLong = 4,
    SelectLong = 5
};

#endif
