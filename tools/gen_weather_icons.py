#!/usr/bin/env python3
"""把 WeatherApp.cpp 里的 7 个程序位图转成 NCI2 字节流（单帧），
输出 src/icons/weather_icons_nci2.inc，供 IconData.cpp #include。
重新生成：python tools/gen_weather_icons.py
"""

C_SUN = 0xFFB000
C_CLOUD = 0x9AA4B0
C_RAIN = 0x4499FF
C_SNOW = 0xE8F4FF
C_BOLT = 0xFFDD33
C_FOG = 0x7A8288

S, C, R, W, B, F, _ = C_SUN, C_CLOUD, C_RAIN, C_SNOW, C_BOLT, C_FOG, 0

GLYPHS = {
    "weather_sun": [
        [S,0,0,0,0,0,0,S],
        [0,S,0,0,0,0,S,0],
        [0,0,S,S,S,S,0,0],
        [0,0,S,S,S,S,0,0],
        [0,0,S,S,S,S,0,0],
        [0,0,S,S,S,S,0,0],
        [0,S,0,0,0,0,S,0],
        [S,0,0,0,0,0,0,S],
    ],
    "weather_suncloud": [
        [S,0,0,0,0,0,0,0],
        [S,S,S,0,0,C,C,0],
        [0,S,0,0,C,C,C,0],
        [0,0,0,C,C,C,C,C],
        [0,0,0,C,C,C,C,0],
        [0,0,0,0,0,0,0,0],
        [0,0,0,0,0,0,0,0],
        [0,0,0,0,0,0,0,0],
    ],
    "weather_cloud": [
        [0,0,0,0,0,0,0,0],
        [0,0,C,C,C,0,0,0],
        [0,C,C,C,C,C,0,0],
        [C,C,C,C,C,C,C,C],
        [0,C,C,C,C,C,C,0],
        [0,0,0,0,0,0,0,0],
        [0,0,0,0,0,0,0,0],
        [0,0,0,0,0,0,0,0],
    ],
    "weather_fog": [
        [0,0,0,0,0,0,0,0],
        [0,0,0,0,0,0,0,0],
        [0,F,F,F,F,F,F,0],
        [0,0,0,0,0,0,0,0],
        [F,F,F,F,F,F,0,0],
        [0,0,0,0,0,0,0,0],
        [0,0,F,F,F,F,F,F],
        [0,0,0,0,0,0,0,0],
    ],
    "weather_rain": [
        [0,0,C,C,C,0,0,0],
        [0,C,C,C,C,C,0,0],
        [C,C,C,C,C,C,C,0],
        [0,C,C,C,C,C,0,0],
        [0,0,0,0,0,0,0,0],
        [R,0,0,R,0,0,R,0],
        [0,R,0,0,R,0,0,R],
        [0,0,0,0,0,0,0,0],
    ],
    "weather_snow": [
        [0,0,C,C,C,0,0,0],
        [0,C,C,C,C,C,0,0],
        [C,C,C,C,C,C,C,0],
        [0,C,C,C,C,C,0,0],
        [0,0,0,0,0,0,0,0],
        [0,W,0,0,W,0,0,0],
        [0,0,0,W,0,0,W,0],
        [0,W,0,0,0,0,0,0],
    ],
    "weather_storm": [
        [0,0,C,C,C,0,0,0],
        [0,C,C,C,C,C,0,0],
        [C,C,C,C,C,C,C,0],
        [0,C,C,C,C,C,0,0],
        [0,0,0,B,B,0,0,0],
        [0,0,B,B,0,0,0,0],
        [0,0,0,B,B,0,0,0],
        [0,0,B,0,0,0,0,0],
    ],
}


def rgb565(c):
    r = (c >> 16) & 0xFF
    g = (c >> 8) & 0xFF
    b = c & 0xFF
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def to_nci2(glyph):
    # header: magic, w=8, h=8, frames=1, flags=FLAG_RGB565, frameMs=1000, reserved
    data = bytearray([0x4E, 0x43, 0x49, 0x32, 8, 8, 1, 1, 0xE8, 0x03, 0, 0])
    for row in glyph:
        for px in row:
            v = rgb565(px)
            data += bytes([v & 0xFF, v >> 8])  # little-endian
    return data


def format_array(name, data):
    lines = [f"const uint8_t {name.upper()}_NCI2[] PROGMEM = {{"]
    for i in range(0, len(data), 12):
        chunk = ",".join(f"0x{b:02X}" for b in data[i : i + 12])
        lines.append("    " + chunk + ",")
    lines.append("};")
    return "\n".join(lines)


out = ["// 由 tools/gen_weather_icons.py 生成，勿手改", ""]
# 顺序：NCI2 字节数组 → BuiltinIcon 结构体（引用数组，必须在其后）→ 汇总表
for name, glyph in GLYPHS.items():
    data = to_nci2(glyph)
    assert len(data) == 12 + 128, len(data)
    out.append(format_array(name, data))
    out.append("")

for name in GLYPHS:
    out.append(
        f'const BuiltinIcon {name.upper()} = {{"{name}", {name.upper()}_NCI2, sizeof({name.upper()}_NCI2)}};'
    )
out.append("")
# 汇总表由 IconData.cpp 的 ALL[] 显式列出，这里不生成，避免匿名命名空间未使用告警

inc = "\n".join(out) + "\n"

path = "src/icons/weather_icons_nci2.inc"
with open(path, "w", encoding="utf-8") as f:
    f.write(inc)
print(f"wrote {path} ({len(inc)} bytes), {len(GLYPHS)} icons x 140 bytes")
