#!/usr/bin/env python3
"""Core2の代わりに最後まで遊び、話と時間を出す。中継プログラムを動かしてから使う。
使い方: python3 tools/play.py 舞台 [種] [--dice 6,1,6]   舞台は sea sky yokai desert space museum"""
import argparse
import http.client
import json
import random
import time
from pathlib import Path

p = argparse.ArgumentParser()
p.add_argument("world")
p.add_argument("seed", nargs="?", type=int, default=None)
p.add_argument("--dice", default="")
p.add_argument("--replace", action="store_true", help="中断した話があっても、消して始める")
a = p.parse_args()
config = json.loads((Path(__file__).parent.parent / "relay/config.json").read_text("utf8"))
rng = random.Random(a.seed)
dice = [int(x) for x in a.dice.split(",") if x]


def post(path, body):
    c = http.client.HTTPConnection("127.0.0.1", config["port"], timeout=40)
    t = time.monotonic()
    c.request("POST", path, json.dumps(body), {"X-Adventure-Key": config["key"]})
    r = json.loads(c.getresponse().read())
    return r, time.monotonic() - t


v, s = post("/start", {"world": a.world, "replace": a.replace})
times = [s]
while "error" not in v:
    if v["scene"] == 1:
        print("目的:", v["goal"])
    print(f"{v['scene']} [{times[-1]:.1f}秒 {len(v['story'])}字] {v['story']}")
    if not v["choices"]:
        print("題名:", v["title"], "/ 目", v["rolls"])
        print("点数:", *post("/score", {"sid": v["sid"]}))
        break
    choice = rng.randrange(3)
    roll = (dice.pop(0) if dice else rng.randint(1, 6)) if v["need"] else 0
    print("   " + " / ".join(("▶" if i == choice else "") + c for i, c in enumerate(v["choices"]))
          + (f"  サイコロ{roll}({v['need']}以上で成功)" if roll else ""))
    v, s = post("/next", {"sid": v["sid"], "scene": v["scene"], "choice": choice, "roll": roll})
    times.append(s)
else:
    print("エラー:", v["error"], f"{times[-1]:.1f}秒")
print("秒:", " ".join(f"{t:.1f}" for t in times), "| 2場面目からの平均", round(sum(times[1:]) / max(1, len(times) - 1), 2))
