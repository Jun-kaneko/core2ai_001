#!/usr/bin/env python3
"""選び方の採点が、同じ話でどれくらいばらつくかを測る。runs/ にある tools/play.py の記録を使う。
使い方: python3 tools/score_trial.py 温度 回数 記録..."""
import json
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent.parent / "relay"))
import server
from adventure import SCORE_SYSTEM, choice_points, parse_score, score_prompt, SCORE_SCHEMA

temperature, count, files = float(sys.argv[1]), int(sys.argv[2]), sys.argv[3:]
ollama = server.Ollama("gemma2:9b")
for f in files:
    text = Path(f).read_text("utf8")
    goal = re.search(r"目的: (.*)", text)[1]
    stories = re.findall(r"^\d \[.*?\] (.*)$", text, re.M)
    chosen = re.findall(r"▶([^/\n]*?)(?: /|  サイコロ|$)", text, re.M)
    messages = [{"role": "system", "content": SCORE_SYSTEM}, {"role": "user", "content": score_prompt(goal, stories, chosen)}]
    print(Path(f).name, goal, chosen)
    for _ in range(count):
        t = time.monotonic()
        raw = ollama.ask(messages, SCORE_SCHEMA, 30, temperature)
        try:
            p = parse_score(raw)
            print("  ", choice_points(p["marks"]), "点", p["marks"], p["comment"], f"{time.monotonic() - t:.1f}秒")
        except ValueError as e:
            print("  ", e, raw)
