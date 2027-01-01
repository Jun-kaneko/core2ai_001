"""実機を操作しながら画面をPNGに保存する。書き込みはしないが、開くとCore2が再起動する。
使い方: /opt/homebrew/Cellar/esptool/5.7.0/libexec/bin/python tools/shots.py ポート 出力.png 手順...
手順: d = カードゲームを自動で1手進める / D30 = それを30回 / c20 = コインを20枚にする(-1で最初に戻す) / t160,67 = そこに触れる / r = 本体を振る / h = 中央下の丸印 / i = 状態 / b0,71 = 舞台0の最高得点を71にする(-1で消す) / f9 = 次の返事を失敗にする(仮の物語だけ)
      w1.5 = 1.5秒待つ / W = 返事が届くまで待つ / s = 画面を撮る"""
import struct
import sys
import time
import zlib

import serial

port, out, steps = sys.argv[1], sys.argv[2], sys.argv[3:]
s = serial.Serial()
s.port, s.baudrate, s.timeout, s.dtr, s.rts = port, 115200, 0.2, False, False
s.open()


def collect(end, limit):
    lines, t = [], time.time()
    while time.time() - t < limit:
        l = s.readline().decode("utf8", "replace").strip()
        if l:
            lines.append(l)
            if not l.startswith("IMG:"):
                print(l)
        if end and l.startswith(end):
            break
    return lines


def grab():
    for _ in range(3):
        s.write(b"s\n")
        px, w, h = b"", 0, 0
        try:
            for l in collect("IMG:end", 15):
                if l.startswith("IMG:begin"):
                    w, h = map(int, l.split()[1:])
                elif l.startswith("IMG:") and l != "IMG:end":
                    d = bytes.fromhex(l[4:])
                    px += b"".join(bytes([d[i + 1]]) * d[i] for i in range(0, len(d), 2))
        except (ValueError, IndexError):
            continue
        if w and len(px) == w * h:
            return px
    sys.exit("画面を受け取れませんでした")


images = []
collect("[", 6)
time.sleep(0.5)
for step in steps:
    if step == "s":
        images.append(grab())
    elif step[0] == "D":
        for _ in range(int(step[1:])):
            s.write(b"d\n")
            time.sleep(0.25)
            s.reset_input_buffer()
    elif step == "W":
        seen = collect("[", 45)
        if not any("reply" in l for l in seen):
            print("返事が届きませんでした")
    elif step[0] == "w":
        collect(None, float(step[1:]))
    else:
        s.write(step.encode() + b"\n")
        collect("INFO:" if step == "i" else None, 2 if step == "i" else 0.2)
s.write(b"R\n")  # 操作のあとは再起動して、ふつうに遊べる状態に戻す
time.sleep(0.3)
if not images:
    sys.exit()
W, H, cols = 320, 240, min(3, len(images))
rows = (len(images) + cols - 1) // cols
rgb = bytearray(W * cols * H * rows * 3)
for n, px in enumerate(images):
    ox, oy = n % cols * W, n // cols * H
    for i, c in enumerate(px):
        o = ((oy + i // W) * W * cols + ox + i % W) * 3
        rgb[o:o + 3] = bytes([(c >> 5) * 255 // 7, (c >> 2 & 7) * 255 // 7, (c & 3) * 85])
raw = b"".join(b"\0" + bytes(rgb[y * W * cols * 3:(y + 1) * W * cols * 3]) for y in range(H * rows))
chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
with open(out, "wb") as f:
    f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W * cols, H * rows, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
