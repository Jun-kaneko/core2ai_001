#!/bin/sh
# 中継プログラムを裏で動かす。
# 使い方: tools/relay.sh          動かす(動いていれば、動かし直す)
#         tools/relay.sh status   動いているかを見る
#         tools/relay.sh stop     止める
# --local を付けて動かすと、このPCの中からだけ受け付ける
cd "$(dirname "$0")/.."
mkdir -p runs
port=$(python3 -c "import json; print(json.load(open('relay/config.json'))['port'])")

running() {
  [ -f runs/relay.pid ] && case "$(ps -p "$(cat runs/relay.pid)" -o command= 2>/dev/null)" in *relay/server.py*) true ;; *) false ;; esac
}
answers() { [ "$(curl -s -m 2 -o /dev/null -w '%{http_code}' "http://127.0.0.1:$port/")" = 501 ]; }  # 見るだけの依頼は501で断る作り

status() {
  if answers; then echo "中継プログラム: 動作中"; else echo "中継プログラム: 停止中"; fi
  if curl -s -m 2 -o /dev/null http://127.0.0.1:11434/api/version; then echo "Ollama: 動作中"; else echo "Ollama: 停止中"; fi
}

if [ "$1" = status ]; then
  status
  exit
fi
if running; then
  kill "$(cat runs/relay.pid)"
  sleep 0.5
fi
rm -f runs/relay.pid
if [ "$1" != stop ]; then
  nohup python3 relay/server.py "$@" >> runs/relay.log 2>&1 &
  echo $! > runs/relay.pid
  for _ in 1 2 3 4 5 6 7 8 9 10; do answers && break; sleep 1; done
fi
status
