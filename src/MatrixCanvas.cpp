#include "MatrixCanvas.h"

#include <cstring>
#include <pgmspace.h>

namespace
{
const uint8_t DIGITS[10][7] = {
    {0b1111, 0b1001, 0b1001, 0b1001, 0b1001, 0b1001, 0b1111},
    {0b0010, 0b0110, 0b0010, 0b0010, 0b0010, 0b0010, 0b0111},
    {0b1111, 0b0001, 0b0001, 0b1111, 0b1000, 0b1000, 0b1111},
    {0b1111, 0b0001, 0b0001, 0b0111, 0b0001, 0b0001, 0b1111},
    {0b1001, 0b1001, 0b1001, 0b1111, 0b0001, 0b0001, 0b0001},
    {0b1111, 0b1000, 0b1000, 0b1111, 0b0001, 0b0001, 0b1111},
    {0b1111, 0b1000, 0b1000, 0b1111, 0b1001, 0b1001, 0b1111},
    {0b1111, 0b0001, 0b0010, 0b0010, 0b0100, 0b0100, 0b0100},
    {0b1111, 0b1001, 0b1001, 0b1111, 0b1001, 0b1001, 0b1111},
    {0b1111, 0b1001, 0b1001, 0b1111, 0b0001, 0b0001, 0b1111},
};

struct Glyph
{
    char c;
    uint8_t rows[5];
};

const Glyph GLYPHS[] = {
    {'0', {0b111, 0b101, 0b101, 0b101, 0b111}},
    {'1', {0b010, 0b110, 0b010, 0b010, 0b111}},
    {'2', {0b111, 0b001, 0b111, 0b100, 0b111}},
    {'3', {0b111, 0b001, 0b111, 0b001, 0b111}},
    {'4', {0b101, 0b101, 0b111, 0b001, 0b001}},
    {'5', {0b111, 0b100, 0b111, 0b001, 0b111}},
    {'6', {0b111, 0b100, 0b111, 0b101, 0b111}},
    {'7', {0b111, 0b001, 0b001, 0b001, 0b001}},
    {'8', {0b111, 0b101, 0b111, 0b101, 0b111}},
    {'9', {0b111, 0b101, 0b111, 0b001, 0b111}},
    {':', {0b000, 0b010, 0b000, 0b010, 0b000}},
    {'!', {0b010, 0b010, 0b010, 0b000, 0b010}},
    {'.', {0b000, 0b000, 0b000, 0b000, 0b100}}, // 点画在最左列，配合窄步进 2 使左右各只空 1 列
    {',', {0b000, 0b000, 0b000, 0b010, 0b100}},
    {'/', {0b001, 0b001, 0b010, 0b100, 0b100}},
    {'?', {0b110, 0b001, 0b010, 0b000, 0b010}},
    {'\'', {0b010, 0b010, 0b000, 0b000, 0b000}},
    {'+', {0b000, 0b010, 0b111, 0b010, 0b000}},
    {'=', {0b000, 0b111, 0b000, 0b111, 0b000}},
    {'_', {0b000, 0b000, 0b000, 0b000, 0b111}},
    {'%', {0b101, 0b001, 0b010, 0b100, 0b101}},
    {'#', {0b101, 0b111, 0b101, 0b111, 0b101}},
    {'@', {0b111, 0b101, 0b111, 0b100, 0b111}},
    {'(', {0b001, 0b010, 0b010, 0b010, 0b001}},
    {')', {0b100, 0b010, 0b010, 0b010, 0b100}},
    {'A', {0b010, 0b101, 0b111, 0b101, 0b101}},
    {'B', {0b110, 0b101, 0b110, 0b101, 0b110}},
    {'C', {0b111, 0b100, 0b100, 0b100, 0b111}},
    {'D', {0b110, 0b101, 0b101, 0b101, 0b110}},
    {'E', {0b111, 0b100, 0b110, 0b100, 0b111}},
    {'F', {0b111, 0b100, 0b110, 0b100, 0b100}},
    {'G', {0b111, 0b100, 0b101, 0b101, 0b111}},
    {'H', {0b101, 0b101, 0b111, 0b101, 0b101}},
    {'I', {0b111, 0b010, 0b010, 0b010, 0b111}},
    {'J', {0b011, 0b001, 0b001, 0b101, 0b111}},
    {'K', {0b101, 0b101, 0b110, 0b101, 0b101}},
    {'L', {0b100, 0b100, 0b100, 0b100, 0b111}},
    {'M', {0b101, 0b111, 0b111, 0b101, 0b101}},
    {'N', {0b101, 0b111, 0b111, 0b111, 0b101}},
    {'O', {0b111, 0b101, 0b101, 0b101, 0b111}},
    {'P', {0b110, 0b101, 0b110, 0b100, 0b100}},
    {'Q', {0b111, 0b101, 0b101, 0b111, 0b001}},
    {'R', {0b110, 0b101, 0b110, 0b101, 0b101}},
    {'S', {0b111, 0b100, 0b111, 0b001, 0b111}},
    {'T', {0b111, 0b010, 0b010, 0b010, 0b010}},
    {'U', {0b101, 0b101, 0b101, 0b101, 0b111}},
    {'V', {0b101, 0b101, 0b101, 0b101, 0b010}},
    {'W', {0b101, 0b101, 0b111, 0b111, 0b101}},
    {'X', {0b101, 0b101, 0b010, 0b101, 0b101}},
    {'Y', {0b101, 0b101, 0b010, 0b010, 0b010}},
    {'Z', {0b111, 0b001, 0b010, 0b100, 0b111}},
    {'-', {0b000, 0b000, 0b111, 0b000, 0b000}},
    {' ', {0b000, 0b000, 0b000, 0b000, 0b000}},
};

const uint8_t *glyphFor(char c)
{
    if (c >= 'a' && c <= 'z')
        c = static_cast<char>(c - 'a' + 'A');
    for (const auto &g : GLYPHS)
        if (g.c == c)
            return g.rows;
    return GLYPHS[sizeof(GLYPHS) / sizeof(GLYPHS[0]) - 1].rows;
}

// 字符步进（含右侧 1 列间隔）。常规字符 3 列字形 + 1 列间隔 = 4。
// 小数点 '.' 只有 1 列像素，若也按 4 步进，左右会各空出 2 列；改为 2（1 列点 + 1 列间隔），
// 使其左右各只空 1 列，与相邻数字的间距一致。字形表中 '.' 的点已移到最左列。
inline uint8_t glyphAdvance(char c)
{
    return c == '.' ? 2 : 4;
}
}

MatrixCanvas::MatrixCanvas(CRGB *leds, uint8_t width, uint8_t height, Layout layout)
    : leds_(leds), width_(width), height_(height), layout_(layout)
{
}

uint8_t MatrixCanvas::width() const { return width_; }
uint8_t MatrixCanvas::height() const { return height_; }
uint16_t MatrixCanvas::count() const { return static_cast<uint16_t>(width_) * height_; }
MatrixCanvas::Layout MatrixCanvas::layout() const { return layout_; }

void MatrixCanvas::configure(uint8_t width, uint8_t height, Layout layout)
{
    width_ = width;
    height_ = height;
    layout_ = layout;
}

void MatrixCanvas::copyFrom(const MatrixCanvas &src)
{
    if (src.width_ == width_ && src.height_ == height_ && src.layout_ == layout_)
    {
        memcpy(leds_, src.leds_, static_cast<size_t>(count()) * sizeof(CRGB));
        return;
    }
    for (uint8_t y = 0; y < height_; ++y)
        for (uint8_t x = 0; x < width_; ++x)
            pixel(x, y, src.colorAt(x, y));
}

const char *MatrixCanvas::layoutName() const
{
    switch (layout_)
    {
    case Layout::ProgressiveHorizontal:
        return "progressive-horizontal";
    case Layout::Progressive8x8TilesHorizontal:
        return "progressive-8x8-tiles-horizontal";
    case Layout::ZigzagHorizontal:
    default:
        return "zigzag-horizontal";
    }
}

uint16_t MatrixCanvas::xy(uint8_t x, uint8_t y) const
{
    if (x >= width_ || y >= height_)
        return 0;
    if (layout_ == Layout::Progressive8x8TilesHorizontal)
    {
        constexpr uint8_t TILE_WIDTH = 8;
        constexpr uint8_t TILE_HEIGHT = 8;
        const uint16_t tileColumns = width_ / TILE_WIDTH;
        const uint16_t tileIndex = (y / TILE_HEIGHT) * tileColumns + (x / TILE_WIDTH);
        const uint16_t localIndex = (y % TILE_HEIGHT) * TILE_WIDTH + (x % TILE_WIDTH);
        return tileIndex * TILE_WIDTH * TILE_HEIGHT + localIndex;
    }
    if (layout_ == Layout::ZigzagHorizontal && (y & 0x01))
        return y * width_ + (width_ - 1 - x);
    return y * width_ + x;
}

void MatrixCanvas::clear(uint32_t color)
{
    fill_solid(leds_, count(), CRGB(color));
}

void MatrixCanvas::pixel(int x, int y, uint32_t color)
{
    if (x < 0 || y < 0 || x >= width_ || y >= height_)
        return;
    leds_[xy(static_cast<uint8_t>(x), static_cast<uint8_t>(y))] = CRGB(color);
}

uint32_t MatrixCanvas::rawColorAt(uint16_t index) const
{
    const CRGB &c = leds_[index];
    return (static_cast<uint32_t>(c.r) << 16) | (static_cast<uint32_t>(c.g) << 8) | c.b;
}

uint32_t MatrixCanvas::colorAt(int x, int y) const
{
    if (x < 0 || y < 0 || x >= width_ || y >= height_)
        return 0;
    return rawColorAt(xy(static_cast<uint8_t>(x), static_cast<uint8_t>(y)));
}

void MatrixCanvas::drawDigit4x7(uint8_t digit, int x, int y, uint32_t color)
{
    if (digit > 9)
        return;
    for (int row = 0; row < 7; ++row)
        for (int col = 0; col < 4; ++col)
            if (DIGITS[digit][row] & (1 << (3 - col)))
                pixel(x + col, y + row, color);
}

void MatrixCanvas::drawColon4x7(int x, int y, uint32_t color, bool visible)
{
    if (!visible)
        return;
    pixel(x, y + 2, color);
    pixel(x, y + 4, color);
}

void MatrixCanvas::drawSmallText3x5(const String &text, int x, int y, uint32_t color, int minX, int maxX)
{
    int cursor = x;
    for (size_t i = 0; i < text.length(); ++i)
    {
        const uint8_t *rows = glyphFor(text[i]);
        for (int row = 0; row < 5; ++row)
        {
            for (int col = 0; col < 3; ++col)
            {
                if (rows[row] & (1 << (2 - col)))
                {
                    int px = cursor + col;
                    if (px >= minX && px <= maxX)
                        pixel(px, y + row, color);
                }
            }
        }
        cursor += glyphAdvance(text[i]);
    }
}


void MatrixCanvas::drawMarqueeSmallText3x5(const String &text, int minX, int maxX, int y, uint32_t color, uint32_t elapsedMs, bool alignCenter, uint16_t stepMs, uint16_t pauseMs)
{
    if (minX > maxX)
        return;
    const int viewWidth = maxX - minX + 1;
    const int textWidth = smallTextWidth(text);

    if (textWidth <= viewWidth)
    {
        // 宽度放得下，无需滚动
        const int startX = alignCenter ? (minX + (viewWidth - textWidth) / 2) : minX;
        drawSmallText3x5(text, startX, y, color, minX, maxX);
        return;
    }

    // 文字超出视口：采用“两端停留 + 平滑往复滚动”
    const int maxOffset = textWidth - viewWidth;
    const uint32_t scrollDuration = static_cast<uint32_t>(maxOffset) * (stepMs == 0 ? 1 : stepMs);
    const uint32_t cycle = pauseMs + scrollDuration + pauseMs + 600;
    const uint32_t phase = elapsedMs % (cycle == 0 ? 1 : cycle);

    int offset = 0;
    if (phase < pauseMs)
    {
        offset = 0;
    }
    else if (phase < pauseMs + scrollDuration)
    {
        offset = static_cast<int>((phase - pauseMs) / (stepMs == 0 ? 1 : stepMs));
        if (offset > maxOffset)
            offset = maxOffset;
    }
    else
    {
        offset = maxOffset;
    }

    drawSmallText3x5(text, minX - offset, y, color, minX, maxX);
}

void MatrixCanvas::drawBitmap(int x, int y, uint8_t width, uint8_t height, const uint32_t *pixels, bool progmem)
{
    if (!pixels)
        return;

    for (uint8_t row = 0; row < height; ++row)
    {
        for (uint8_t col = 0; col < width; ++col)
        {
            const uint16_t index = row * width + col;
            const uint32_t color = progmem ? pgm_read_dword(&pixels[index]) : pixels[index];
            if (color != 0)
                pixel(x + col, y + row, color);
        }
    }
}

int MatrixCanvas::smallTextWidth(const String &text) const
{
    if (text.length() == 0)
        return 0;
    int advance = 0;
    for (size_t i = 0; i < text.length(); ++i)
        advance += glyphAdvance(text[i]);
    return advance - 1; // 末尾不含最后一个字符右侧的间隔列
}

String MatrixCanvas::toJson() const
{
    String json;
    json.reserve(2300);
    json += "{\"width\":";
    json += width_;
    json += ",\"height\":";
    json += height_;
    json += ",\"pixels\":[";
    for (uint8_t y = 0; y < height_; ++y)
    {
        for (uint8_t x = 0; x < width_; ++x)
        {
            if (x || y)
                json += ',';
            json += colorAt(x, y);
        }
    }
    json += "]}";
    return json;
}
