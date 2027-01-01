#!/usr/bin/env python3
"""開発用。決まった文の話を指定の場面まで進めた保存を作る。今の保存は上書きされるので、先に控えておくこと。
使い方: python3 tools/fake_save.py 場面(1〜7)"""
import json
import sys
from pathlib import Path

root = Path(__file__).parent.parent
sys.path.insert(0, str(root / "relay"))
from adventure import Adventures


def ask(messages, schema, timeout):
    n = sum(m["role"] == "user" for m in messages)
    return json.dumps({"goal": "消えた鈴を見つける", "story": f"きみは{n}番目の部屋に着いた。奥から、小さな鈴の音が聞こえてくる。",
                       "choices": ["音のする方へ進む", "足あとを調べる", "だれかに話を聞く"]}, ensure_ascii=False)


a = Adventures(ask, file=root / "relay/save.json")
v = a.start("yokai", True)
while v["scene"] < int(sys.argv[1]):
    v = a.next(v["sid"], v["scene"], 0, 5 if v["need"] else 0)
print("保存した場面:", v["scene"])
