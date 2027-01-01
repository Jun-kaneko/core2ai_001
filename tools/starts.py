#!/usr/bin/env python3
"""第1場面だけを舞台ごとに1つずつ作り、話の違いと時間を見る。中継プログラムを動かしてから使う。"""
import http.client
import json
import time
from pathlib import Path

config = json.loads((Path(__file__).parent.parent / "relay/config.json").read_text("utf8"))
for world in ("sea", "sky", "yokai", "desert", "space", "museum"):
    c = http.client.HTTPConnection("127.0.0.1", config["port"], timeout=40)
    t = time.monotonic()
    c.request("POST", "/start", json.dumps({"world": world, "replace": True}), {"X-Adventure-Key": config["key"]})
    v = json.loads(c.getresponse().read())
    print(f"{world} {time.monotonic() - t:.1f}秒", v.get("error") or f"[{v['goal']}] {v['story']} {' / '.join(v['choices'])}")
