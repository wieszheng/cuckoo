#ifndef ICONPLAYER_H
#define ICONPLAYER_H

#include <Arduino.h>
#include "MatrixCanvas.h"
#include "icons/IconData.h"

namespace IconPlayer
{
// 按名字解析并绘制一个图标，链条：
//   /ICONS/<iconName>.nci  →  同名内置图标  →  fallback（可为 nullptr）
// 三条路径共用同一个 NciIcon 解码器与计时语义。
bool draw(MatrixCanvas &canvas, const String &iconName, const BuiltinIcon *fallback, int x, int y, uint32_t nowMs = millis());
}

#endif
