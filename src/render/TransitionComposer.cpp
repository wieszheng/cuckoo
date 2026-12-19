#include "render/TransitionComposer.h"

#include <math.h>

namespace transition
{
namespace
{

constexpr float kPi = 3.14159265f;
// 每列最多晚 50% 的进度出发，让 Rain/Melt 的"雨帘"错开而不是整体同步
constexpr float kLaneStagger = 0.5f;

inline float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

inline float smoothstep(float t)
{
    t = clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}

// 便宜的整数哈希：给每个像素/块一个稳定的"显现顺序"，不依赖 RNG 状态
inline uint32_t hash2(int x, int y)
{
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float lane01(int x)
{
    return static_cast<float>(hash2(x, 0x5A17) >> 8) * (1.0f / 16777216.0f);
}

inline uint8_t channel(uint32_t color, uint8_t index)
{
    return static_cast<uint8_t>((color >> (16 - 8 * index)) & 0xFF);
}

inline uint32_t makeColor(uint8_t r, uint8_t g, uint8_t b)
{
    return (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b;
}

// 线性插值：a 是起点，t=0 时完全 a，t=1 时完全 b
inline uint32_t mixColor(uint32_t a, uint32_t b, float t)
{
    const int ar = channel(a, 0), ag = channel(a, 1), ab = channel(a, 2);
    const int br = channel(b, 0), bg = channel(b, 1), bb = channel(b, 2);
    return makeColor(static_cast<uint8_t>(ar + static_cast<int>((br - ar) * t)),
                     static_cast<uint8_t>(ag + static_cast<int>((bg - ag) * t)),
                     static_cast<uint8_t>(ab + static_cast<int>((bb - ab) * t)));
}

// 亮度缩放（保留色调），k=0 全黑、k=1 原色
inline uint32_t scaleColor(uint32_t color, float k)
{
    if (k <= 0.0f)
        return 0;
    if (k >= 1.0f)
        return color;
    return makeColor(static_cast<uint8_t>(channel(color, 0) * k),
                     static_cast<uint8_t>(channel(color, 1) * k),
                     static_cast<uint8_t>(channel(color, 2) * k));
}

// 百叶窗叶片宽度：八分之一屏，但不窄于 4 列（屏很小的时候退化为整屏宽度）
inline int blindWidth(int w)
{
    const int bw = w / 8;
    if (bw > 4)
        return bw;
    if (w < 4)
        return w > 0 ? w : 1;
    return 4;
}

}  // namespace

void compose(MatrixCanvas &out, const MatrixCanvas &from, const MatrixCanvas &to,
             Transition effect, float p, int8_t dir)
{
    const int w = out.width();
    const int h = out.height();
    if (w <= 0 || h <= 0)
        return;

    if (p <= 0.0f)
    {
        out.copyFrom(from);
        return;
    }
    if (p >= 1.0f)
    {
        out.copyFrom(to);
        return;
    }

    if (transitionIsEased(effect))
        p = smoothstep(p);

    const bool backward = dir < 0;

    switch (effect)
    {
    // 旧画面压暗到黑，新画面从黑提亮
    case Transition::Dim:
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                out.pixel(x, y, p < 0.5f ? scaleColor(from.colorAt(x, y), 1.0f - 2.0f * p)
                                         : scaleColor(to.colorAt(x, y), 2.0f * p - 1.0f));
        return;

    // 新画面以中心为原点放大（等价于旧画面被框外的新画面覆盖）
    case Transition::Zoom:
    {
        const float cx = (w - 1) * 0.5f;
        const float cy = (h - 1) * 0.5f;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                if (p <= 0.02f)
                {
                    out.pixel(x, y, from.colorAt(x, y));
                    continue;
                }
                const int sx = static_cast<int>(cx + (x - cx) / p);
                const int sy = static_cast<int>(cy + (y - cy) / p);
                const bool inside = sx >= 0 && sx < w && sy >= 0 && sy < h;
                out.pixel(x, y, inside ? to.colorAt(sx, sy) : from.colorAt(x, y));
            }
        return;
    }

    // 垂直环形滚动：旧画面往上卷走，新画面从底部跟进来
    case Transition::Rotate:
    {
        const int off = static_cast<int>(p * h) * (backward ? -1 : 1);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const int sy = y + off;
                const uint32_t px = (sy >= 0 && sy < h) ? from.colorAt(x, sy)
                                                        : to.colorAt(x, ((sy % h) + h) % h);
                out.pixel(x, y, px);
            }
        return;
    }

    // 逐像素按固定哈希顺序溶解。阈值取 24 位，避免 float -> uint32 的边界溢出
    case Transition::Pixelate:
    {
        const uint32_t thresh = static_cast<uint32_t>(p * 16777215.0f);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                out.pixel(x, y, (hash2(x, y) & 0xFFFFFFu) < thresh ? to.colorAt(x, y)
                                                                 : from.colorAt(x, y));
        return;
    }

    // 从左右两侧边缘向中间合拢揭开（新画面先出现在两条边，再往中间长）
    case Transition::Curtain:
    {
        const int reveal = static_cast<int>(p * (w / 2 + 1));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const int edge = x < w / 2 ? x : (w - 1 - x);
                out.pixel(x, y, edge < reveal ? to.colorAt(x, y) : from.colorAt(x, y));
            }
        return;
    }

    // 以中心为圆心的波前扩散
    case Transition::Ripple:
    {
        const float cx = (w - 1) * 0.5f;
        const float cy = (h - 1) * 0.5f;
        const float maxR = sqrtf(cx * cx + cy * cy);
        const float r2 = (p * maxR) * (p * maxR);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const float dx = x - cx;
                const float dy = y - cy;
                out.pixel(x, y, (dx * dx + dy * dy) <= r2 ? to.colorAt(x, y) : from.colorAt(x, y));
            }
        return;
    }

    // 两级台阶收暗 + 两级台阶提亮，中间过一遍暗场
    case Transition::Blink:
    {
        const bool second = p >= 0.5f;
        const float half = second ? (p - 0.5f) * 2.0f : p * 2.0f;
        constexpr int steps = 3;
        const int stepIdx = static_cast<int>(clamp01(half) * steps);
        const float level = second ? static_cast<float>(stepIdx) / steps
                                   : 1.0f - static_cast<float>(stepIdx) / steps;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                out.pixel(x, y, scaleColor((second ? to : from).colorAt(x, y), level));
        return;
    }

    // 一条垂直硬边从左向右扫过，像进度条刷新
    case Transition::Reload:
    {
        const int cut = static_cast<int>(p * w);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                out.pixel(x, y, x < cut ? to.colorAt(x, y) : from.colorAt(x, y));
        return;
    }

    case Transition::Fade:
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                out.pixel(x, y, mixColor(from.colorAt(x, y), to.colorAt(x, y), p));
        return;

    // 新画面从一侧滑入覆盖旧画面
    case Transition::Cover:
    {
        const int off = static_cast<int>(p * w);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                uint32_t px;
                if (backward)
                    px = x < off ? to.colorAt(x + w - off, y) : from.colorAt(x, y);
                else
                    px = x >= w - off ? to.colorAt(x - (w - off), y) : from.colorAt(x, y);
                out.pixel(x, y, px);
            }
        return;
    }

    // 旧画面向一侧滑走，露出静止的新画面
    case Transition::Uncover:
    {
        const int off = static_cast<int>(p * w);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const int sx = backward ? x - off : x + off;
                out.pixel(x, y, (sx >= 0 && sx < w) ? from.colorAt(sx, y) : to.colorAt(x, y));
            }
        return;
    }

    // 从中间竖缝向两边裂开（与 Curtain 相反：中心先显影，向边缘扩散）
    case Transition::Split:
    {
        const int c = w / 2;
        const int reveal = static_cast<int>(p * (c + 1));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const int edge = x < c ? (c - 1 - x) : (x - c);
                out.pixel(x, y, edge < reveal ? to.colorAt(x, y) : from.colorAt(x, y));
            }
        return;
    }

    // 竖向百叶窗，所有叶片同步打开
    case Transition::Blinds:
    {
        const int bw = blindWidth(w);
        const int reveal = static_cast<int>(p * bw);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                out.pixel(x, y, (x % bw) < reveal ? to.colorAt(x, y) : from.colorAt(x, y));
        return;
    }

    // 4x2 像素块为单位的随机揭示，比 Pixelate 更"块状"
    case Transition::Blocks:
    {
        const uint32_t thresh = static_cast<uint32_t>(p * 16777215.0f);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                out.pixel(x, y, (hash2(x / 4, y / 2) & 0xFFFFFFu) < thresh ? to.colorAt(x, y)
                                                                          : from.colorAt(x, y));
        return;
    }

    // 旧画面过曝到纯白，再从白落到新画面
    case Transition::Flash:
    {
        constexpr uint32_t white = 0xFFFFFF;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                out.pixel(x, y, p < 0.5f ? mixColor(from.colorAt(x, y), white, p * 2.0f)
                                         : mixColor(white, to.colorAt(x, y), p * 2.0f - 1.0f));
        return;
    }

    // 曼哈顿距离菱形扩散
    case Transition::Diamond:
    {
        const float cx = (w - 1) * 0.5f;
        const float cy = (h - 1) * 0.5f;
        const float d = p * (cx + cy);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const float dist = fabsf(x - cx) + fabsf(y - cy);
                out.pixel(x, y, dist <= d ? to.colorAt(x, y) : from.colorAt(x, y));
            }
        return;
    }

    // 正弦形竖边横扫：span 两端各补一个振幅，保证 p=0/1 时波峰完全在屏外
    case Transition::Wave:
    {
        const float amp = h * 0.5f;
        const float span = w + 2.0f * amp;
        const float front = p * span - amp;
        const float k = 2.0f * kPi / (h > 1 ? h - 1 : 1);
        for (int y = 0; y < h; ++y)
        {
            const float edge = front + amp * sinf(y * k);
            for (int x = 0; x < w; ++x)
            {
                const int col = backward ? (w - 1 - x) : x;
                out.pixel(x, y, col < edge ? to.colorAt(x, y) : from.colorAt(x, y));
            }
        }
        return;
    }

    // 每列错峰下落，旧画面被一起拖下去
    case Transition::Rain:
        for (int x = 0; x < w; ++x)
        {
            const float delay = kLaneStagger * lane01(x);
            const int off = static_cast<int>(
                lroundf(clamp01((p - delay) / (1.0f - kLaneStagger)) * static_cast<float>(h)));
            for (int y = 0; y < h; ++y)
            {
                const int sy = backward ? y + off : y - off;
                out.pixel(x, y, (sy >= 0 && sy < h) ? from.colorAt(x, sy)
                                                    : to.colorAt(x, backward ? sy - h : sy + h));
            }
        }
        return;

    // 同样的错峰下落，但新画面静止，旧画面像融化一样流走
    case Transition::Melt:
        for (int x = 0; x < w; ++x)
        {
            const float delay = kLaneStagger * lane01(x);
            const int off = static_cast<int>(
                lroundf(clamp01((p - delay) / (1.0f - kLaneStagger)) * static_cast<float>(h)));
            for (int y = 0; y < h; ++y)
            {
                const int sy = backward ? y + off : y - off;
                out.pixel(x, y, (sy >= 0 && sy < h) ? from.colorAt(x, sy) : to.colorAt(x, y));
            }
        }
        return;

    // 奇偶行朝相反方向滑出/滑入
    case Transition::Interlace:
    {
        const int off = static_cast<int>(p * w);
        for (int y = 0; y < h; ++y)
        {
            const bool left = ((y & 1) == 0) != backward;
            for (int x = 0; x < w; ++x)
            {
                const int sx = left ? x + off : x - off;
                out.pixel(x, y, (sx >= 0 && sx < w) ? from.colorAt(sx, y)
                                                    : to.colorAt(left ? sx - w : sx + w, y));
            }
        }
        return;
    }

    // Slide 和兜底（Random 已在 resolveTransition 里消解，走到这里按 Slide 处理）
    case Transition::Slide:
    case Transition::Random:
    case Transition::None:
    case Transition::Count:
    default:
    {
        const int off = static_cast<int>(p * w);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const int sx = backward ? (x - off) : (x + off);
                uint32_t px;
                if (backward)
                    px = sx >= 0 ? from.colorAt(sx, y) : to.colorAt(sx + w, y);
                else
                    px = sx < w ? from.colorAt(sx, y) : to.colorAt(sx - w, y);
                out.pixel(x, y, px);
            }
        return;
    }
    }
}

}  // namespace transition
