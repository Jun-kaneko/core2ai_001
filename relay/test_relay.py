"""python3 -m unittest discover relay   (Ollamaは使わない)"""
import http.client
import json
import threading
import unittest

import server
from adventure import *

OK = {"story": "きみは扉を開けた。中から光があふれた。", "choices": ["中に入る", "声をかける", "そっと閉める"]}


def scripted(*replies):
    """決めた返事を順に返す、Ollamaの代わり。受け取ったメッセージも残す。"""
    queue, seen = list(replies), []

    def ask(messages, schema, timeout):
        seen.append(messages)
        r = queue.pop(0) if len(queue) > 1 else queue[0]
        if isinstance(r, Exception):
            raise r
        return r if isinstance(r, str) else json.dumps(r, ensure_ascii=False)

    ask.seen = seen
    return ask


def storyteller(messages, schema, timeout):
    """場面ごとに違う話を返す。"""
    n = sum(m["role"] == "user" for m in messages)
    out = {"story": f"きみは{n}番目の部屋に着いた。", "choices": ["進む", "調べる", "話す"]}
    return json.dumps({**out, "goal": "宝を見つける", "title": "部屋の冒険"}, ensure_ascii=False)


class Check(unittest.TestCase):
    def bad(self, reply, kind="scene", previous=()):
        with self.assertRaises(ValueError) as c:
            parse(reply if isinstance(reply, str) else json.dumps(reply, ensure_ascii=False), kind, previous)
        return str(c.exception)

    def test_ok(self):
        self.assertEqual(parse(json.dumps(OK), "scene"), OK)

    def test_shape(self):
        for r in ('{"story": "途中', "[]", "3", {"choices": OK["choices"]}, {**OK, "story": 5}, {**OK, "choices": "a"},
                  {**OK, "choices": OK["choices"][:2]}, {**OK, "choices": [1, 2, 3]}):
            self.bad(r)
        self.bad(OK, "first")
        self.bad(OK, "end")

    def test_text(self):
        self.assertIn("「餃」", self.bad({**OK, "story": "きみは餃子を食べた。"}))
        self.assertIn("英字", self.bad({**OK, "story": "きみはdoorを開けた。"}))
        self.assertIn("111文字", self.bad({**OK, "story": "あ" * 110 + "。"}))
        self.assertIn("途中", self.bad({**OK, "story": "きみは扉を"}))
        full = "きみは長い廊下を歩いて、大きな青い扉の前にようやくたどり着いた。"
        self.assertEqual(parse(json.dumps({**OK, "story": full + "すると、"}), "scene")["story"], full)
        self.assertIn("前の場面", self.bad(OK, previous=[OK["story"]]))
        self.assertIn("空", self.bad({**OK, "story": " "}))
        self.assertIn("18文字", self.bad({**OK, "choices": ["あ" * 18, "い", "う"]}))
        self.assertIn("同じ", self.bad({**OK, "choices": ["進む", "進む。", "戻る"]}))

    def test_bad_title_is_replaced(self):
        out = parse(json.dumps({**OK, "title": "Night"}), "end")
        self.assertEqual((out["story"], out["title"]), (OK["story"], "きみの冒険"))

    def test_clean(self):
        self.assertEqual(clean("やった! \n本当?"), "やった！本当？")
        self.assertEqual(clean("か\u3099"), "が")

    def test_shorten(self):
        a, b = "あ" * 39 + "。", "い" * 30 + "。"
        self.assertEqual(shorten(a + b + "う" * 20 + "。", 80), a + b)
        one = "あ" * 90 + "。"
        self.assertEqual(shorten(one, 80), one)
        self.assertEqual(shorten("あ。" + one, 80), "あ。" + one)  # 短くなりすぎる
        talk = "「" + "あ" * 40 + "。" + "い" * 50 + "」と言った。"
        self.assertEqual(shorten(talk, 80), talk)  # せりふの途中では切らない

    def test_worlds_and_fixed_text_are_drawable(self):
        for w in WORLDS.values():
            self.assertLessEqual(set(w), GLYPHS)
        root = Path(__file__).parent.parent
        for f in [*root.glob("src/*.cpp"), root / "lib/Adventure/Quest.cpp"]:  # Core2の画面に出す決まった文
            code = re.sub(r"//.*", "", f.read_text("utf8"))
            for text in re.findall(r'"((?:[^"\\\n]|\\.)*)"', code):
                self.assertLessEqual({c for c in text if ord(c) > 127}, GLYPHS, f.name)


class Retry(unittest.TestCase):
    def test_reason_is_sent_back(self):
        ask = scripted("壊れた返事", OK)
        self.assertEqual(write_scene(ask, [], "scene")["story"], OK["story"])
        self.assertIn("JSON", ask.seen[1][-1]["content"])

    def test_gives_up(self):
        ask = scripted("壊れた返事")
        with self.assertRaises(AdventureError) as c:
            write_scene(ask, [], "scene")
        self.assertEqual((c.exception.code, len(ask.seen)), ("bad_reply", TRIES))

    def test_stops_when_time_is_up(self):
        times = iter([0, 0, 0, 24, 24])
        ask = scripted("壊れた返事")
        with self.assertRaises(AdventureError):
            write_scene(ask, [], "scene", clock=lambda: next(times))
        self.assertEqual(len(ask.seen), 1)


class Flow(unittest.TestCase):
    def play(self, a, rolls):
        v = a.start("sea")
        while v["scene"] < TOTAL:
            v = a.next(v["sid"], v["scene"], 1, rolls[v["scene"]] if v["need"] else 0)
        return v

    def test_whole_story(self):
        for rolls, wins, word in (({2: 6, 4: 6, 6: 1}, 2, "明るい結末"), ({2: 2, 4: 3, 6: 4}, 1, "半分しか")):
            seen = []
            a = Adventures(lambda m, s, t: seen.append(m) or storyteller(m, s, t))
            v = self.play(a, rolls)
            self.assertEqual((v["scene"], v["choices"], v["title"], v["wins"]), (8, [], "部屋の冒険", wins))
            self.assertIn(word, seen[-1][-1]["content"])
            self.assertEqual(len(seen), TOTAL)

    def test_dice_result_reaches_prompt(self):
        self.assertIn("成功", next_prompt(3, "宝", "走る", 3, 1))
        self.assertIn("失敗", next_prompt(3, "宝", "走る", 2, 0))
        self.assertNotIn("サイコロ", next_prompt(4, "宝", "走る", 0, 0))

    def test_same_request_is_not_written_twice(self):
        calls = []
        a = Adventures(lambda m, s, t: calls.append(1) or storyteller(m, s, t))
        v = a.start("sky")
        one = a.next(v["sid"], 1, 0)
        self.assertEqual(a.next(v["sid"], 1, 0), one)
        self.assertEqual(len(calls), 2)
        with self.assertRaises(AdventureError) as c:
            a.next(v["sid"], 1, 2)
        self.assertEqual(c.exception.code, "stale")

    def test_failure_keeps_the_scene(self):
        broken = []
        a = Adventures(lambda m, s, t: "x" if broken else storyteller(m, s, t))
        v = a.start("sky")
        broken.append(1)
        with self.assertRaises(AdventureError):
            a.next(v["sid"], 1, 0)
        broken.clear()
        self.assertEqual(a.next(v["sid"], 1, 0)["scene"], 2)

    def test_bad_input(self):
        a = Adventures(storyteller)
        v = a.start("sky")
        for args in ((v["sid"], 1, 3), (v["sid"], 0, 0), (v["sid"], 8, 0), (v["sid"], 1, 0, 4), (v["sid"], "1", 0),
                     (v["sid"], True, 0), (None, 1, 0), ("ない", 1, 0)):
            with self.assertRaises(AdventureError):
                a.next(*args)
        a.next(v["sid"], 1, 0)
        for roll in (0, 7, -1):
            with self.assertRaises(AdventureError):
                a.next(v["sid"], 2, 0, roll)
        with self.assertRaises(AdventureError):
            a.start("moon")

    def test_old_stories_are_dropped(self):
        a = Adventures(storyteller)
        first = a.start("sky")["sid"]
        for _ in range(Adventures.MAX):
            a.start("sky")
        self.assertEqual(len(a.sessions), Adventures.MAX)
        self.assertNotIn(first, a.sessions)


class Http(unittest.TestCase):
    def setUp(self):
        self.key = "k" * 20
        self.warmed = threading.Event()
        server.log = lambda **k: None
        self.s = server.Server(("127.0.0.1", 0), server.make_handler(self.key, Adventures(storyteller), self.warmed.set))
        threading.Thread(target=self.s.serve_forever, args=(0.02,), daemon=True).start()

    def tearDown(self):
        self.s.shutdown()
        self.s.server_close()

    def post(self, path, body, key=None, raw=None, method="POST"):
        c = http.client.HTTPConnection("127.0.0.1", self.s.server_port, timeout=5)
        c.request(method, path, raw if raw is not None else json.dumps(body), {"X-Adventure-Key": self.key if key is None else key})
        r = c.getresponse()
        data = r.read()
        c.close()
        return r.status, json.loads(data) if method == "POST" else None

    def test_key(self):
        for key in ("", "wrong", self.key + "x"):
            self.assertEqual(self.post("/start", {"world": "sea"}, key), (403, {"error": "bad_key"}))

    def test_play(self):
        status, v = self.post("/start", {"world": "sea"})
        self.assertEqual((status, v["scene"]), (200, 1))
        self.assertEqual(self.post("/next", {"sid": v["sid"], "scene": 1, "choice": 0})[1]["scene"], 2)
        self.assertEqual(self.post("/next", {"sid": "ない", "scene": 1, "choice": 0}), (410, {"error": "gone"}))

    def test_only_adventure(self):
        for path in ("/api/chat", "/api/generate", "/"):
            self.assertEqual(self.post(path, {})[0], 404)
        self.assertEqual(self.post("/start", {}, method="GET")[0], 501)

    def test_bad_body(self):
        for raw in ("{", "[]", "x" * 2000, "\xff"):
            self.assertEqual(self.post("/start", None, raw=raw.encode("latin-1"))[0], 400)
        self.assertEqual(self.post("/start", {"world": ["sea"]})[0], 400)

    def test_hello_warms(self):
        self.assertEqual(self.post("/hello", {}), (200, {"ok": True}))
        self.assertTrue(self.warmed.wait(2))


class Ollama(unittest.TestCase):
    def test_no_cloud(self):
        with self.assertRaises(SystemExit):
            server.Ollama("gpt-oss:20b-cloud")

    def test_down(self):
        old, server.OLLAMA = server.OLLAMA, ("127.0.0.1", 1)
        try:
            with self.assertRaises(AdventureError) as c:
                server.Ollama("gemma2:9b").ask([], {}, 2)
            self.assertEqual(c.exception.code, "ollama_down")
        finally:
            server.OLLAMA = old


if __name__ == "__main__":
    unittest.main()
