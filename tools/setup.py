#!/usr/bin/env python3
"""自分用の設定ファイルを2つ作る。どちらもGitに入らない。あるファイルは書き換えない。
合言葉は乱数で作り、画面には出さない。Wi-Fiの名前とパスワードは、あとで自分で include/secrets.h に書く。"""
import json
import os
import re
import secrets
import subprocess
from pathlib import Path

root = Path(__file__).parent.parent
config, header = root / "relay/config.json", root / "include/secrets.h"


def write(path, text):
    with os.fdopen(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w", encoding="utf8") as f:
        f.write(text)
    print("作成:", path.relative_to(root))


if not config.exists():
    sample = json.loads((root / "relay/config.example.json").read_text("utf8"))
    write(config, json.dumps({**sample, "key": secrets.token_urlsafe(24)}, ensure_ascii=False, indent=2) + "\n")
if not header.exists():
    settings = json.loads(config.read_text("utf8"))
    name = subprocess.run(["scutil", "--get", "LocalHostName"], capture_output=True, text=True).stdout.strip()
    ip = ""
    for port in ("en0", "en1"):
        ip = ip or subprocess.run(["ipconfig", "getifaddr", port], capture_output=True, text=True).stdout.strip()
    text = (root / "include/secrets.example.h").read_text("utf8")
    text = re.sub(r"^// 見本。.*\n", "// 自分用の設定。Gitに入れない。\n", text)
    for key, value in (("RELAY_HOST", f'"{name}.local"'), ("RELAY_IP", f'"{ip}"'), ("RELAY_PORT", settings["port"]), ("RELAY_KEY", f'"{settings["key"]}"')):
        text = re.sub(rf"(#define {key} )(\"[^\"]*\"|\d+).*", lambda m: m[1] + str(value), text)
    write(header, text)
