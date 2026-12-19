#ifndef TEXTSCROLLER_H
#define TEXTSCROLLER_H

#include <Arduino.h>
#include "MatrixCanvas.h"

class TextScroller
{
public:
    void begin(const String &text, uint32_t color, uint32_t nowMs, uint16_t speedMsPerPixel = 80);
    void render(MatrixCanvas &canvas, uint32_t nowMs, int y = 1);
    bool finished(MatrixCanvas &canvas, uint32_t nowMs) const;
    bool scrolling(MatrixCanvas &canvas) const;
    const String &text() const;

private:
    String text_;
    uint32_t color_ = 0xFFFFFF;
    uint32_t startedAtMs_ = 0;
    uint16_t speedMsPerPixel_ = 80;
};

#endif
