#!/usr/bin/env python3
"""tools/shots.py が作ったPNGから画面を選び、1枚の画像に並べる(記事用)。
使い方: python3 tools/tiles.py 出力.png 横の枚数 入力.png:0 入力.png:3 ...(番号は左上から0、1、2…)"""
import struct
import sys
import zlib

W, H, GAP = 320, 240, 8


def read(path):
    d = open(path, "rb").read()
    w, h = struct.unpack(">II", d[16:24])
    i, raw = 8, b""
    while i < len(d):
        n = struct.unpack(">I", d[i:i + 4])[0]
        if d[i + 4:i + 8] == b"IDAT":
            raw += d[i + 8:i + 8 + n]
        i += n + 12
    raw = zlib.decompress(raw)
    step = w * 3 + 1
    return w, [raw[y * step + 1:(y + 1) * step] for y in range(h)]


out, cols, names = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
rows = (len(names) + cols - 1) // cols
w, h = W * cols + GAP * (cols - 1), H * rows + GAP * (rows - 1)
pic = [bytearray(b"\xff" * w * 3) for _ in range(h)]
for k, name in enumerate(names):
    path, n = name.rsplit(":", 1)
    sw, src = read(path)
    sx, sy = int(n) % (sw // W) * W, int(n) // (sw // W) * H
    dx, dy = k % cols * (W + GAP), k // cols * (H + GAP)
    for y in range(H):
        pic[dy + y][dx * 3:(dx + W) * 3] = src[sy + y][sx * 3:(sx + W) * 3]


def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))


with open(out, "wb") as f:
    f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(b"\0" + bytes(r) for r in pic), 9)) + chunk(b"IEND", b""))
