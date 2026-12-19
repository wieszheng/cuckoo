#ifndef MATRIXCANVAS_H
#define MATRIXCANVAS_H

#include <Arduino.h>
#include <FastLED.h>

class MatrixCanvas
{
public:
    enum class Layout : uint8_t
    {
        ZigzagHorizontal = 0,
        ProgressiveHorizontal = 1,
        Progressive8x8TilesHorizontal = 2
    };

    MatrixCanvas(CRGB *leds, uint8_t width, uint8_t height, Layout layout = Layout::ZigzagHorizontal);

    uint8_t width() const;
    uint8_t height() const;
    uint16_t count() const;
    Layout layout() const;
    const char *layoutName() const;

    // 复用同一块缓冲区，只在尺寸/布局变化时改元数据（不重新分配、不清屏）
    void configure(uint8_t width, uint8_t height, Layout layout);

    void clear(uint32_t color = 0x000000);
    void pixel(int x, int y, uint32_t color);
    uint32_t colorAt(int x, int y) const;

    // 整帧拷贝：尺寸与布局一致时走 memcpy，否则逐像素回退
    void copyFrom(const MatrixCanvas &src);

    void drawDigit4x7(uint8_t digit, int x, int y, uint32_t color);
    void drawColon4x7(int x, int y, uint32_t color, bool visible);
    void drawSmallText3x5(const String &text, int x, int y, uint32_t color, int minX = 0, int maxX = 255);
    void drawMarqueeSmallText3x5(const String &text, int minX, int maxX, int y, uint32_t color, uint32_t elapsedMs, bool alignCenter = true, uint16_t stepMs = 45, uint16_t pauseMs = 1200);
    void drawBitmap(int x, int y, uint8_t width, uint8_t height, const uint32_t *pixels, bool progmem = true);
    int smallTextWidth(const String &text) const;

    String toJson() const;

private:
    uint16_t xy(uint8_t x, uint8_t y) const;
    uint32_t rawColorAt(uint16_t index) const;

    CRGB *leds_;
    uint8_t width_;
    uint8_t height_;
    Layout layout_;
};

#endif
