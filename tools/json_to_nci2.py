#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""帧 JSON → NCI2 图标转换器（cuckoo 固件用）

输入 JSON 格式（与 pack_anim_bin.py 相同）：
    { "<状态名>": [ 帧, ... ], ... }
    帧 = 8 行 × 32 列 × [r,g,b]（逻辑行主序，不烘走线）

每个状态输出一个 .nci 文件（NCI2 格式，RGB565，匀速 frameMs）：
    magic "NCI2" | w | h | frameCount | flags=0x01 | frameMs(LE) | reserved | 像素

用法：
    python json_to_nci2.py wifi-cuckoo-frames.json out/ --prefix cuckoo --fps 8
    python json_to_nci2.py wifi-cuckoo-frames.json out/ --prefix cuckoo --fps 8 --states connected failed

上传到设备：
    curl -X PUT --data-binary @out/cuckoo_connected.nci \\
         http://<设备IP>/api/v1/icons/cuckoo_connected
"""
import argparse
import json
import sys
from pathlib import Path

MAX_W, MAX_H, MAX_FRAMES = 32, 8, 60


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def pack_nci2(frames, frame_ms):
    h = len(frames[0])
    w = len(frames[0][0])
    if not (1 <= w <= MAX_W and 1 <= h <= MAX_H):
        raise ValueError('尺寸 %dx%d 超出 %dx%d 上限' % (w, h, MAX_W, MAX_H))
    if not (1 <= len(frames) <= MAX_FRAMES):
        raise ValueError('帧数 %d 超出 1..%d' % (len(frames), MAX_FRAMES))
    for f in frames:
        if len(f) != h or any(len(row) != w for row in f):
            raise ValueError('帧尺寸不一致')

    out = bytearray(b'NCI2')
    out += bytes([w, h, len(frames), 0x01])           # flags: RGB565，无 VARTIME
    out += frame_ms.to_bytes(2, 'little') + b'\x00\x00'
    for f in frames:
        for row in f:
            for r, g, b in row:
                out += rgb565(r, g, b).to_bytes(2, 'little')
    return w, h, bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('input', help='帧 JSON 文件')
    ap.add_argument('outdir', help='输出目录')
    ap.add_argument('--prefix', default='icon', help='输出文件名前缀（默认 icon）')
    ap.add_argument('--fps', type=float, default=8, help='帧率（默认 8）')
    ap.add_argument('--states', nargs='*', help='只转换指定状态（默认全部）')
    args = ap.parse_args()

    data = json.loads(Path(args.input).read_text(encoding='utf-8'))
    # 兼容两种输入：{状态: [帧...]} 字典，或纯 [帧...] 列表（单动画）
    if isinstance(data, list):
        data = {'': data}
    frame_ms = max(30, round(1000 / args.fps))
    outdir = Path(args.outdir)
    outdir.mkdir(parents=True, exist_ok=True)

    states = args.states or list(data.keys())
    for state in states:
        if state not in data:
            print('跳过未知状态: %s' % state, file=sys.stderr)
            continue
        w, h, blob = pack_nci2(data[state], frame_ms)
        name = '%s_%s' % (args.prefix, state) if state else args.prefix
        path = outdir / (name + '.nci')
        path.write_bytes(blob)
        print('%s: %dx%d, %d 帧 @ %dms, %d B' % (path, w, h, len(data[state]), frame_ms, len(blob)))


if __name__ == '__main__':
    main()
