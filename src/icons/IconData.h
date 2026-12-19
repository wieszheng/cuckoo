#ifndef ICONDATA_H
#define ICONDATA_H

#include <Arduino.h>

// 内置图标：与 LittleFS 自定义图标共用同一 NCI2 字节流格式，
// 解码只有 NciIcon 一份。绘制经 NciIcon::drawMem。
struct BuiltinIcon
{
    const char *name;
    const uint8_t *data; // NCI2 字节流（PROGMEM）
    size_t length;
};

namespace IconData
{
const BuiltinIcon *staticIcon();
const BuiltinIcon *gifIcon();
const BuiltinIcon *find(const String &name);
String listJson();
}

#endif
