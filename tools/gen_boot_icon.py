#!/usr/bin/env python3
"""生成内置开机动画 boot 的 NCI2 字节流（32x8 多帧，VARTIME 逐帧延时），
输出 src/icons/boot_icon_nci2.inc，供 IconData.cpp #include。

动画三段（只播一遍）：
  1. 彩虹柱从左到右擦入（8 帧，每帧 4 列）
  2. 暗彩虹打底 + "NEO" 文字呼吸（8 帧，白/浅青交替）
  3. 从左到右擦出至全黑（4 帧）

共 20 帧 ~1.4s，简单克制。颜色按"屏幕观感"的 sRGB hex 直写：
开机动画绕过 gamma 分级（固定满亮度直通），灯珠上看到的就是这里写的色。
重新生成：python tools/gen_boot_icon.py
"""

import colorsys

W, H = 32, 8
TEXT = "NEO"
WHITE = 0xFFFFFF
CYAN = 0x00E5FF

# 3x5 字形（与 MatrixCanvas.cpp 的 GLYPHS 一致，bit 高位在左）
GLYPHS = {
    "N": [0b101, 0b111, 0b111, 0b111, 0b101],
    "E": [0b111, 0b100, 0b110, 0b100, 0b111],
    "O": [0b111, 0b101, 0b101, 0b101, 0b111],
}


def rgb565(v):
    if v == 0:
        return 0  # 0 = 透明（画布已清屏）
    r = (v >> 16) & 0xFF
    g = (v >> 8) & 0xFF
    b = v & 0xFF
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def rainbow(x):
    """第 x 列的彩虹色（全饱和、全亮度，按 sRGB 观感直写）"""
    h = x / W
    r, g, b = colorsys.hsv_to_rgb(h, 1.0, 1.0)
    return (int(r * 255) << 16) | (int(g * 255) << 8) | int(b * 255)


def dim(v, k):
    return int(((v >> 16) & 0xFF) * k) << 16 | int(((v >> 8) & 0xFF) * k) << 8 | int((v & 0xFF) * k)


def text_pixels():
    """返回 (x, y) 集合：'NEO' 以 3x5 字体、4px 步进居中"""
    tw = len(TEXT) * 4 - 1
    x0 = (W - tw) // 2
    y0 = 1
    px = set()
    cursor = x0
    for ch in TEXT:
        rows = GLYPHS[ch]
        for row in range(5):
            for col in range(3):
                if rows[row] & (1 << (2 - col)):
                    px.add((cursor + col, y0 + row))
        cursor += 4
    return px


TEXT_PX = text_pixels()


def frame(fill_cols, text_color, bg_scale=1.0):
    """fill_cols: 已点亮的列数（0..W）；其余列为黑"""
    grid = [[0] * W for _ in range(H)]
    for x in range(fill_cols):
        c = dim(rainbow(x), bg_scale)
        for y in range(H):
            grid[y][x] = c
    if text_color:
        for (x, y) in TEXT_PX:
            if x < fill_cols:
                grid[y][x] = text_color
    return grid


frames = []
delays = []

# 1) 擦入：每帧点亮 4 列
for i in range(1, 9):
    frames.append(frame(i * 4, None))
    delays.append(45)

# 2) 呼吸文字：暗彩虹打底，白/浅青交替
for i in range(8):
    color = WHITE if (i // 2) % 2 == 0 else CYAN
    frames.append(frame(W, color, bg_scale=0.35))
    delays.append(120)

# 3) 擦出：每帧熄灭 8 列（最后一帧全黑）
for i in range(1, 5):
    frames.append(frame(W - i * 8, None))
    delays.append(45)

assert len(frames) == len(delays) and len(frames) <= 60

# NCI2 头：magic, w, h, frames, flags(RGB565|VARTIME), frameMs(展示参考), reserved
data = bytearray([0x4E, 0x43, 0x49, 0x32, W, H, len(frames), 0x03, 110, 0, 0, 0])
for d in delays:
    data += bytes([d & 0xFF, d >> 8])
for g in frames:
    for row in g:
        for px in row:
            v = rgb565(px)
            data += bytes([v & 0xFF, v >> 8])  # little-endian

lines = ["// 由 tools/gen_boot_icon.py 生成，勿手改", ""]
lines.append(f"const uint8_t BOOT_NCI2[] PROGMEM = {{")
for i in range(0, len(data), 12):
    chunk = ",".join(f"0x{b:02X}" for b in data[i : i + 12])
    lines.append("    " + chunk + ",")
lines.append("};")
lines.append("")
lines.append('const BuiltinIcon BOOT = {"boot", BOOT_NCI2, sizeof(BOOT_NCI2)};')
lines.append("")

inc = "\n".join(lines) + "\n"
path = "src/icons/boot_icon_nci2.inc"
with open(path, "w", encoding="utf-8") as f:
    f.write(inc)
print(f"wrote {path}: {len(frames)} frames, {len(data)} bytes")
