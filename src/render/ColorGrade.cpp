#include "render/ColorGrade.h"

#include <cmath>
#include <cstring>

void ColorGrade::setGamma(float gamma)
{
    gamma = constrain(gamma, MIN_GAMMA, MAX_GAMMA);
    if (gamma == gamma_)
        return;
    gamma_ = gamma;
    rebuild();
}

void ColorGrade::setBrightness(uint8_t brightness)
{
    if (brightness == brightness_)
        return;
    brightness_ = brightness;
    rebuild();
}

void ColorGrade::rebuild()
{
    // gamma 曲线用 16-bit 承载：8-bit 直接做 gamma 会让暗部丢档，
    // 亮度乘法在线性光域（gamma 之后）做，暗色按 1/65535 分辨率缩，
    // 通道间比例（= 色相）得以保留
    gamma16_[0] = 0;
    for (int i = 1; i < 256; ++i)
    {
        const float f = powf(i / 255.0f, gamma_);
        long v = lroundf(f * 65535.0f);
        if (v < 1)
            v = 1; // 点亮通道的下限：曲线本身永不输出 0
        else if (v > 65535)
            v = 65535;
        gamma16_[i] = static_cast<uint16_t>(v);
    }

    identity_ = true;
    for (int i = 0; i < 256; ++i)
    {
        const uint32_t light = static_cast<uint32_t>(gamma16_[i]) * brightness_ / 255u;
        // 65535 → 255 的换算用 (x + 128) / 257 做四舍五入（257 = 65535/255）
        uint8_t out = static_cast<uint8_t>((light + 128u) / 257u);
        // 点亮通道保底：亮度 >0 时非零输入至少输出 1，暗 UI 色不会黑掉
        if (out == 0 && i > 0 && brightness_ > 0)
            out = 1;
        lut_[i] = out;
        if (out != static_cast<uint8_t>(i))
            identity_ = false;
    }
}

void ColorGrade::apply(const CRGB *src, CRGB *dst, size_t count) const
{
    if (identity_)
    {
        memcpy(dst, src, count * sizeof(CRGB));
        return;
    }
    for (size_t i = 0; i < count; ++i)
    {
        dst[i].r = lut_[src[i].r];
        dst[i].g = lut_[src[i].g];
        dst[i].b = lut_[src[i].b];
    }
}
