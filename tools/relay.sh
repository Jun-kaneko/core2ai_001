#!/bin/sh
# 中継を裏で動かし直す。使い方: tools/relay.sh [--local]  止めるとき: tools/relay.sh stop
cd "$(dirname "$0")/.."
mkdir -p runs
if [ -f runs/relay.pid ]; then
  pid=$(cat runs/relay.pid)
  case "$(ps -p "$pid" -o command= 2>/dev/null)" in *relay/server.py*) kill "$pid" ;; esac
  rm runs/relay.pid
fi
[ "$1" = stop ] && exit
sleep 0.3
nohup python3 relay/server.py "$@" >> runs/relay.log 2>&1 &
echo $! > runs/relay.pid
