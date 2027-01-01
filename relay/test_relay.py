"""python3 -m unittest discover relay   (Ollamaは使わない)"""
import http.client
import json
import tempfile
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
    """場面ごとに違う話を返す。採点なら全部2点。"""
    if "marks" in schema["properties"]:
        return json.dumps({"marks": [2] * 7, "comment": "よく考えたね！"}, ensure_ascii=False)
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
            self.assertEqual((v["scene"], v["choices"], v["title"], sum(r > 0 for r in v["rolls"])), (8, [], "部屋の冒険", wins))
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
            a.start("sky", True)
        self.assertEqual(len(a.sessions), Adventures.MAX)
        self.assertNotIn(first, a.sessions)


class Save(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.file = Path(self.dir.name) / "save.json"

    def tearDown(self):
        self.dir.cleanup()

    def open(self, ask=storyteller):
        """中継プログラムを動かし直したのと同じ。"""
        return Adventures(ask, file=self.file)

    def test_resume_after_restart_to_the_end(self):
        v = self.open().start("desert")
        while v["scene"] < TOTAL:
            a = self.open()
            saved = a.saved()
            self.assertEqual({**v, "pending": None}, saved)
            v = a.next(v["sid"], v["scene"], 0, 6 if v["need"] else 0)
        self.assertEqual(v["rolls"], [6, 6, 6])
        a = self.open()
        self.assertIsNone(a.saved())  # 終わった話は「続きから」に出さない
        self.assertEqual(a.score(v["sid"])["total"], 100)  # 採点は動かし直したあとでもできる
        self.assertEqual(self.file.stat().st_mode & 0o777, 0o600)

    def test_roll_cannot_be_changed(self):
        a = self.open()
        v = a.next(a.start("sea")["sid"], 1, 0)
        broken = self.open(lambda *_: "x")
        with self.assertRaises(AdventureError):
            broken.next(v["sid"], 2, 1, 1)
        a = self.open()
        self.assertEqual(a.saved()["pending"], {"choice": 1, "roll": 1, "coins": 0})
        for choice, roll in ((1, 6), (0, 1)):
            with self.assertRaises(AdventureError):
                a.next(v["sid"], 2, choice, roll)
        self.assertEqual(a.next(v["sid"], 2, 1, 1)["rolls"], [-1])
        self.assertIsNone(self.open().saved()["pending"])

    def test_coins(self):
        a = self.open()
        v = a.next(a.start("sea")["sid"], 1, 0)  # 2場面目は3以上で成功
        for coins in (-1, 2, 3, True, "1"):  # 1の目が成功になる枚数は受け取らない
            with self.assertRaises(AdventureError):
                a.next(v["sid"], 2, 0, 2, coins)
        broken = self.open(lambda *_: "x")
        with self.assertRaises(AdventureError):
            broken.next(v["sid"], 2, 0, 2, 1)
        a = self.open()
        self.assertEqual(a.saved()["pending"]["coins"], 1)
        with self.assertRaises(AdventureError):
            a.next(v["sid"], 2, 0, 2, 0)  # 振ったあとで枚数は変えられない
        self.assertEqual(a.next(v["sid"], 2, 0, 2, 1)["rolls"], [2])
        with self.assertRaises(AdventureError):
            a.next(v["sid"], 3, 0, 0, 1)  # サイコロのない場面
        a.next(v["sid"], 3, 0)
        self.assertEqual(a.next(v["sid"], 4, 0, 1, 2)["rolls"], [2, -1])
        self.assertIn("成功", next_prompt(5, "宝", "走る", 2, 1, (), 2))
        self.assertIn("失敗", next_prompt(5, "宝", "走る", 2, 1, (), 1))

    def test_save_from_before_coins(self):
        a = self.open()
        v = a.next(a.start("sea")["sid"], 1, 0)
        data = json.loads(self.file.read_text("utf8"))
        data["last_move"], data["pending"] = [1, 0, 0], [2, 1, 5]
        self.file.write_text(json.dumps(data), "utf8")
        self.assertEqual(self.open().next(v["sid"], 2, 1, 5)["rolls"], [5])

    def test_new_story_replaces_only_when_told(self):
        a = self.open()
        old = a.start("sea")
        with self.assertRaises(AdventureError) as c:
            a.start("sky")
        self.assertEqual(c.exception.code, "has_save")
        with self.assertRaises(AdventureError):
            self.open(lambda *_: "x").start("sky", True)
        self.assertEqual(self.open().saved()["sid"], old["sid"])  # 新しい話ができなければ、前の話は残る
        new = self.open().start("sky", True)
        self.assertEqual(self.open().saved()["sid"], new["sid"])

    def test_drop(self):
        a = self.open()
        v = a.start("sea")
        a.drop("ほかの話")
        self.assertIsNotNone(a.saved())
        a.drop(v["sid"])
        self.assertIsNone(self.open().saved())
        with self.assertRaises(AdventureError):
            a.next(v["sid"], 1, 0)

    def test_broken_file(self):
        for text in ("", "{", "[]", "null", '{"sid": "a"}'):
            self.file.write_text(text)
            self.assertIsNone(self.open().saved())
        self.open().start("sea")
        self.assertIsNotNone(self.open().saved())


class Score(unittest.TestCase):
    def test_points(self):
        self.assertEqual([choice_points([n] * 7) for n in (0, 1, 2)], [0, 20, 40])

    def test_parse(self):
        good = {"marks": [0, 1, 2, 2, 2, 1, 0], "comment": "いいね!"}
        self.assertEqual(parse_score(json.dumps(good)), {**good, "comment": "いいね！"})
        for bad in ("", "[]", "{}", {**good, "marks": [1] * 6}, {**good, "marks": [3] * 7}, {**good, "marks": [True] * 7}):
            with self.assertRaises(ValueError):
                parse_score(bad if isinstance(bad, str) else json.dumps(bad))
        self.assertIn("がんばりました", parse_score(json.dumps({**good, "comment": "good"}))["comment"])

    def test_only_once_and_only_at_the_end(self):
        seen = []
        a = Adventures(storyteller, judge=lambda *m: seen.append(1) or storyteller(*m))
        v = a.start("sea")
        with self.assertRaises(AdventureError):
            a.score(v["sid"])
        while v["scene"] < TOTAL:
            v = a.next(v["sid"], v["scene"], 0, 1 if v["need"] else 0)
        want = {"total": 40, "dice": 0, "choice": 40, "comment": "よく考えたね！"}
        self.assertEqual([a.score(v["sid"]), a.score(v["sid"])], [want, want])
        self.assertEqual(len(seen), 1)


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

    def test_save_routes(self):
        v = self.post("/start", {"world": "sea"})[1]
        self.assertEqual(self.post("/start", {"world": "sky"}), (409, {"error": "has_save"}))
        self.assertEqual(self.post("/saved", {})[1]["saved"]["story"], v["story"])
        self.assertEqual(self.post("/score", {"sid": v["sid"]})[0], 409)
        self.assertEqual(self.post("/drop", {"sid": ["x"]})[0], 200)
        self.assertEqual(self.post("/drop", {"sid": v["sid"]})[0], 200)
        self.assertEqual(self.post("/saved", {}), (200, {"saved": None}))

    def test_saved_warms(self):
        self.assertEqual(self.post("/saved", {}), (200, {"saved": None}))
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
