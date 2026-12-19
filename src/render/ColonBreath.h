#ifndef COLONBREATH_H
#define COLONBREATH_H

#include <Arduino.h>
#include "MatrixCanvas.h"

// 冒号"呼吸"效果：快速渐暗、短暂停灭，再缓慢渐亮，替代 1Hz 硬闪。
//
// 原理：
//   每 2s 一个周期：0.5s 渐暗、0.5s 熄灭停顿、1s 渐亮，峰值对齐整秒。
//   渐暗/渐亮使用半余弦曲线以避免亮度变化突兀。出帧前 ColorGrade 还会做
//   gamma（默认 2.2），因此按感知亮度的 L^(1/2.2) 做预补偿。
//
// 亮度表只算一次（首次调用时），之后是纯查表 + 整数缩放，40FPS 下零负担。
namespace ColonBreath
{

inline constexpr uint16_t PERIOD_MS = 2000; // 亮→暗→亮一个完整周期
inline constexpr uint16_t FADE_OUT_MS = 500;
inline constexpr uint16_t DARK_HOLD_MS = 500;
inline constexpr uint16_t FADE_IN_MS = PERIOD_MS - FADE_OUT_MS - DARK_HOLD_MS;

// 相位 ms（0..PERIOD_MS-1，0 = 峰值）→ 缩放系数 0..255
inline uint8_t levelFor(uint32_t phaseMs)
{
    static uint8_t lut[128];
    static bool ready = false;
    if (!ready)
    {
        for (int i = 0; i < 128; ++i)
        {
            const uint16_t t = i * PERIOD_MS / 128;
            float L = 0.0f;
            if (t < FADE_OUT_MS)
            {
                L = 0.5f + 0.5f * cosf(PI * t / FADE_OUT_MS);
            }
            else if (t >= FADE_OUT_MS + DARK_HOLD_MS)
            {
                const uint16_t fadeInElapsed = t - FADE_OUT_MS - DARK_HOLD_MS;
                L = 0.5f - 0.5f * cosf(PI * fadeInElapsed / FADE_IN_MS);
            }
            lut[i] = static_cast<uint8_t>(lroundf(255.0f * powf(L, 1.0f / 2.2f)));
        }
        ready = true;
    }
    return lut[(phaseMs % PERIOD_MS) * 128 / PERIOD_MS];
}

// 按系数缩放 RGB（level=255 原色返回，0 全黑）
inline uint32_t scaleColor(uint32_t color, uint8_t level)
{
    if (level >= 255)
        return color;
    const uint32_t r = (color >> 16) & 0xFF, g = (color >> 8) & 0xFF, b = color & 0xFF;
    const uint32_t f = level;
    return ((((r * f + 127) / 255) & 0xFF) << 16) |
           ((((g * f + 127) / 255) & 0xFF) << 8) |
           (((b * f + 127) / 255) & 0xFF);
}

// 画 3x5 字体的冒号两点（行 1 / 行 3，x 为冒号字符的中间列像素）。
// drawSmallText3x5 里 ':' 的字形是 1px 宽两点，把原串里的 ':' 换成空格后
// 用这个补画，即可单独控制冒号颜色。
inline void drawColon(MatrixCanvas &canvas, int x, int y, uint32_t color)
{
    if (color == 0)
        return; // 呼吸谷底 = 熄灭，不画（画 0 也一样，省一次写）
    canvas.pixel(x, y + 1, color);
    canvas.pixel(x, y + 3, color);
}

} // namespace ColonBreath

#endif
