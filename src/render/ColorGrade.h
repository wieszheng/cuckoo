#ifndef COLORGRADE_H
#define COLORGRADE_H

#include <Arduino.h>
#include <FastLED.h>

// 出帧前的颜色分级：gamma 曲线 + 软件调光。
//
// 为什么不用 FastLED.setBrightness() 做调光：
//   FastLED 的全局亮度是 8-bit scale，暗色在低亮度下被二次量化——
//   比如夜间 brightness=8 时每个通道只剩 0..8 共 9 个档，
//   0x001525 这种暗蓝的通道比例 21:37 会被压成 1:2，色相直接偏掉。
//   本类用 16-bit 中间值（gamma 表 → 乘亮度 → 四舍五入到 8-bit），
//   暗色在低亮度下保持色相；且"点亮的通道永不归零"（非零输入在亮度 >0
//   时至少输出 1），0x001525 这类暗 UI 色不会黑掉。
//
// 用法：内容帧写在独立缓冲，presentFrame 时 apply() 到 FastLED 的输出帧；
// FastLED.setBrightness 恒为 255，驱动层不再缩放。
class ColorGrade
{
public:
    static constexpr float DEFAULT_GAMMA = 2.2f;
    static constexpr float MIN_GAMMA = 0.5f;
    static constexpr float MAX_GAMMA = 4.0f;

    ColorGrade() { rebuild(); }

    // 两个 setter 都只在值变化时重建 LUT
    void setGamma(float gamma);
    float gamma() const { return gamma_; }
    void setBrightness(uint8_t brightness);
    uint8_t brightness() const { return brightness_; }

    // identity（gamma=1.0 且亮度=255）时 memcpy 直通，零成本
    bool isIdentity() const { return identity_; }

    void apply(const CRGB *src, CRGB *dst, size_t count) const;

private:
    void rebuild();

    float gamma_ = DEFAULT_GAMMA;
    uint8_t brightness_ = 255;
    // 16-bit gamma 曲线（点亮通道下限 1，不抛出 0）
    uint16_t gamma16_[256];
    // 烘焙后的 8-bit 输出 LUT：gamma16[i] × brightness / 255，四舍五入
    uint8_t lut_[256];
    bool identity_ = true;
};

#endif
