#!/usr/bin/env python3
"""Core2とOllamaの間に立つ中継プログラム。家のネットワークの中だけで使い、インターネットには公開しない。
使い方: python3 relay/server.py   (先に tools/setup.py で relay/config.json を作る)"""
import hmac
import http.client
import ipaddress
import json
import random
import socket
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from adventure import WORLDS, AdventureError, Adventures

OLLAMA = ("127.0.0.1", 11434)
MAX_BODY = 1024
DEFAULTS = {"port": 8765, "model": "gemma2:9b", "key": ""}


def log(**fields):
    """時刻と結果だけを出す。合言葉と相手のアドレスは出さない。"""
    if "seconds" in fields:
        fields["seconds"] = round(fields["seconds"], 2)
    print(time.strftime("%H:%M:%S"), json.dumps(fields, ensure_ascii=False), flush=True)


class Ollama:
    def __init__(self, model):
        if "cloud" in model.lower():
            raise SystemExit("名前に cloud が付くモデルは、外のサーバーで動くので使えません")
        self.model = model
        self.lock = threading.Lock()  # 1つずつ頼む

    def _post(self, path, body, timeout):
        conn = http.client.HTTPConnection(*OLLAMA, timeout=max(timeout, 0.1))
        try:
            conn.request("POST", path, json.dumps(body), {"Content-Type": "application/json"})
            r = conn.getresponse()
            data = r.read()
        except TimeoutError:
            raise AdventureError("ollama_slow", 504) from None
        except (OSError, http.client.HTTPException):
            raise AdventureError("ollama_down", 502) from None
        finally:
            conn.close()
        if r.status == 404:
            raise AdventureError("no_model", 502)
        if r.status != 200:
            raise AdventureError("ollama_down", 502)
        try:
            return json.loads(data)
        except ValueError:
            raise AdventureError("ollama_down", 502) from None

    def ask(self, messages, schema, timeout, temperature=0.8):
        deadline = time.monotonic() + timeout
        if not self.lock.acquire(timeout=max(timeout, 0.1)):
            raise AdventureError("busy", 503)
        try:
            body = {
                "model": self.model, "messages": messages, "format": schema, "stream": False, "keep_alive": "15m",
                "options": {"temperature": temperature, "num_ctx": 4096, "num_predict": 300, "seed": random.getrandbits(31)},
            }
            if self.model.startswith("qwen3"):
                body["think"] = False
            return self._post("/api/chat", body, deadline - time.monotonic())["message"]["content"]
        finally:
            self.lock.release()

    def warm(self):
        """モデルを先に読み込ませる。文は作らない。"""
        if not self.lock.acquire(blocking=False):
            return
        try:
            self._post("/api/generate", {"model": self.model, "keep_alive": "15m", "options": {"num_ctx": 4096}}, 60)
        except AdventureError as e:
            log(warm=e.code)
        finally:
            self.lock.release()


def make_handler(key, adventures, warm):
    class Handler(BaseHTTPRequestHandler):
        timeout = 10  # つないだまま何も送らない相手を切る
        server_version, sys_version = "relay", ""

        def log_message(self, *args):
            pass

        def reply(self, status, body):
            data = json.dumps(body, ensure_ascii=False).encode()
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(data)
            self.close_connection = True

        def do_POST(self):
            t = time.monotonic()
            try:
                status, body = 200, self.route()
            except AdventureError as e:
                status, body = e.status, {"error": e.code}
            except TimeoutError:
                self.close_connection = True
                return
            except Exception as e:  # 中継プログラムが落ちないようにし、種類だけを残す
                log(bug=type(e).__name__)
                status, body = 500, {"error": "relay_bug"}
            log(path=self.path if status != 403 else "-", status=status, error=body.get("error"),
                scene=body.get("scene"), seconds=time.monotonic() - t)
            try:
                self.reply(status, body)
            except OSError:
                log(lost="返事を渡す前に切れた")

        def route(self):
            if not ipaddress.ip_address(self.client_address[0]).is_private:
                raise AdventureError("bad_key", 403)
            given = self.headers.get("X-Adventure-Key", "")
            if not hmac.compare_digest(given.encode("latin-1", "replace"), key.encode()):
                raise AdventureError("bad_key", 403)
            length = self.headers.get("Content-Length", "")
            if not length.isdigit() or int(length) > MAX_BODY:
                raise AdventureError("bad_request", 400)
            try:
                body = json.loads(self.rfile.read(int(length)))
            except ValueError:
                raise AdventureError("bad_request", 400) from None
            if not isinstance(body, dict):
                raise AdventureError("bad_request", 400)
            if self.path == "/saved":  # 最初の画面で呼ばれるので、ついでにモデルを読み込ませる
                threading.Thread(target=warm, daemon=True).start()
                return {"saved": adventures.saved()}
            if self.path == "/drop":
                adventures.drop(body.get("sid"))
                return {"ok": True}
            if self.path == "/score":
                return adventures.score(body.get("sid"))
            if self.path == "/start":
                world = body.get("world") if isinstance(body.get("world"), str) else ""
                return adventures.start(world, body.get("replace") is True)
            if self.path == "/next":
                return adventures.next(body.get("sid"), body.get("scene"), body.get("choice"), body.get("roll", 0),
                                       body.get("coins", 0))
            raise AdventureError("bad_request", 404)

    return Handler


class Server(ThreadingHTTPServer):
    daemon_threads = True
    address_family = socket.AF_INET


def main():
    path = Path(__file__).with_name("config.json")
    config = {**DEFAULTS, **(json.loads(path.read_text("utf8")) if path.exists() else {})}
    if len(config["key"]) < 16 or not config["key"].isascii():
        sys.exit("relay/config.json の key に16文字以上の合言葉が必要です。tools/setup.py で作れます")
    if "--model" in sys.argv:  # 比べるとき用
        config["model"] = sys.argv[sys.argv.index("--model") + 1]
    ollama = Ollama(config["model"])
    adventures = Adventures(ollama.ask, log, Path(__file__).with_name("save.json"),
                            judge=lambda *a: ollama.ask(*a, temperature=0))  # 採点は、同じ話なら同じ点になるように
    # --local を付けると、このPCの中からだけ受け付ける
    host = "127.0.0.1" if "--local" in sys.argv else "0.0.0.0"
    server = Server((host, config["port"]), make_handler(config["key"], adventures, ollama.warm))
    log(ready=config["model"], port=config["port"], worlds=len(WORLDS), local=host != "0.0.0.0")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
