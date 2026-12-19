#include "render/TextScroller.h"

void TextScroller::begin(const String &text, uint32_t color, uint32_t nowMs, uint16_t speedMsPerPixel)
{
    text_ = text;
    color_ = color;
    startedAtMs_ = nowMs;
    speedMsPerPixel_ = speedMsPerPixel < 20 ? 20 : speedMsPerPixel;
}

void TextScroller::render(MatrixCanvas &canvas, uint32_t nowMs, int y)
{
    canvas.clear();
    const int textWidth = canvas.smallTextWidth(text_);
    int x = 0;

    if (textWidth <= canvas.width())
    {
        x = (static_cast<int>(canvas.width()) - textWidth) / 2;
    }
    else
    {
        const uint32_t elapsed = nowMs - startedAtMs_;
        const int step = static_cast<int>(elapsed / speedMsPerPixel_);
        x = static_cast<int>(canvas.width()) - step;
    }

    canvas.drawSmallText3x5(text_, x, y, color_);
}

bool TextScroller::finished(MatrixCanvas &canvas, uint32_t nowMs) const
{
    const int textWidth = canvas.smallTextWidth(text_);
    if (textWidth <= canvas.width())
        return false;
    const uint32_t elapsed = nowMs - startedAtMs_;
    const int step = static_cast<int>(elapsed / speedMsPerPixel_);
    return static_cast<int>(canvas.width()) - step < -textWidth;
}

bool TextScroller::scrolling(MatrixCanvas &canvas) const
{
    return canvas.smallTextWidth(text_) > canvas.width();
}

const String &TextScroller::text() const
{
    return text_;
}
