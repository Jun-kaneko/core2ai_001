"""物語の進行、Ollamaへの指示文、返事の検査。通信には触れないので、そのままテストできる。"""
import json
import os
import random
import re
import threading
import time
import unicodedata
from pathlib import Path

TOTAL = 8
# この番号の場面で選ぶと、サイコロを振る。値は成功に必要な目
DICE = {2: 3, 4: 4, 6: 4}
# 文字数。指示文ではこれより短く頼む。守られないことが多いので、画面に入る限り受け取る
COINS_MAX = 2       # サイコロ1回に使えるコイン。1枚ごとに、成功に必要な目が1つ下がる
NEED_MIN = 2        # 1の目は、コインを使っても失敗
STORY_FIT = 80    # 20ドットの字で5行。超えたら文の切れ目で短くする
STORY_MAX = 110   # 切れなければ16ドットの字で出す。これを超えたら作り直す
STORY_MIN = 30    # 短くした結果がこれより短ければ、切らずに残す
ENDING_MAX = 140  # 結末は選択肢がないので、長めでよい
CHOICE_MAX = 17   # 16ドットの字で1行
TITLE_MAX = 14
ENDS = "。！？」…"   # 文の終わりとして認める字
DICE_POINTS = 20   # 成功1回の点。3回で60点
TRIES = 3
BUDGET_S = 25     # 1場面にかけてよい時間。Core2はこれより長く待つ
MIN_TRY_S = 3     # 残りがこれより短ければ、作り直しを始めない

WORLDS = {
    "sea": "海の底に沈んだ古い都。光るクラゲや、しゃべる魚がいる",
    "sky": "雲の上に浮かぶ島々。風の力で飛ぶ船で行き来する",
    "yokai": "妖怪たちが住む山。夜になると祭りの明かりがともる",
    "desert": "砂にうもれた王国。昔の仕かけがまだ動いている",
    "space": "遠い星にある古い宇宙基地。ロボットだけが働いている",
    "museum": "真夜中の博物館。展示品がこっそり動き出す",
}

# 毎回違う話になるように、2つ引いて渡す
WORDS = ("手紙 時計 鈴 笛 卵 鏡 ランプ 王冠 人形 楽譜 種 帽子 鍵 羽 指輪 絵本 迷子 双子 歌 影 約束 誕生日 "
         "忘れ物 合言葉 弟子 料理人 郵便屋 発明家 星のかけら 古い写真").split()

SYSTEM = (
    "あなたは日本語の冒険ゲームの語り手です。小学生にもわかる自然な日本語だけで書きます。"
    "主人公は「きみ」と呼びます。"
    "storyは次の場面を2文、合計70文字以内。"
    "choicesは主人公が次にとる行動を3つ、それぞれ12文字以内で、互いに違う行動にします。"
    "前の選択の結果を必ず話に反映し、話を先へ進めます。同じ出来事をくり返しません。"
)

# 場面ごとの役割。話が8場面で終わりに向かうようにする
STAGES = {
    2: "目的への手がかりを1つ見つける。",
    3: "新しい人物か生き物に出会う。",
    4: "行く手をはばむ困ったことが起きる。",
    5: "目的にかかわる意外な秘密がわかる。",
    6: "目的のすぐ近くまで来る。最大の難関が立ちはだかる。",
    7: "最後の決断をせまられる。目的はまだかなっていない。次の場面で話が終わる。",
}

_TEXT = {"type": "string"}


def _schema(**props):
    return {"type": "object", "properties": props, "required": list(props)}


_CHOICES = {"type": "array", "items": _TEXT, "minItems": 3, "maxItems": 3}
FIRST_SCHEMA = _schema(goal=_TEXT, story=_TEXT, choices=_CHOICES)
SCENE_SCHEMA = _schema(story=_TEXT, choices=_CHOICES)
END_SCHEMA = _schema(story=_TEXT, title=_TEXT)

GLYPHS = frozenset(Path(__file__).with_name("glyphs.txt").read_text("utf8").strip())


class AdventureError(Exception):
    """Core2に理由を伝えるためのエラー。codeは画面の文を選ぶのに使う。"""

    def __init__(self, code, status=400):
        super().__init__(code)
        self.code, self.status = code, status


def clean(text):
    """意味を変えずに直せるところだけを直す。"""
    text = unicodedata.normalize("NFC", text)
    text = re.sub(r"\s+", "", text)
    for a, b in (("!", "！"), ("?", "？"), ("~", "〜"), ("～", "〜"), ("—", "ー"), ("―", "ー"), ("...", "…")):
        text = text.replace(a, b)
    return text


def shorten(text, limit):
    """長すぎる文を、文の切れ目で短くする。短くなりすぎるなら、そのまま返す。"""
    if len(text) <= limit:
        return text
    depth, cut = 0, 0
    for i, c in enumerate(text[:limit]):
        depth += (c == "「") - (c == "」")
        if depth == 0 and c in "。！？」" and text[i + 1] not in "。！？」、とっ":
            cut = i + 1
    return text[:cut] if cut >= STORY_MIN else text


def problem(text, limit):
    """文の問題点を返す。なければNone。作り直しの指示にそのまま使う。"""
    if not text:
        return "文が空"
    if len(text) > limit:
        return f"{len(text)}文字ある。{limit}文字以内にする"
    missing = sorted(set(text) - GLYPHS)
    if missing:
        return f"「{'」「'.join(missing)}」の字は使えない。ひらがなか別の言葉にする"
    if re.search(r"[A-Za-zＡ-Ｚａ-ｚ]", text):
        return "英字を使わない"
    return None


def parse(raw, kind, previous=()):
    """返事のJSONを検査して整える。だめなら理由を ValueError で返す。kindは first、scene、end。"""
    try:
        data = json.loads(raw)
    except ValueError:
        raise ValueError("JSONの形が崩れている") from None
    if not isinstance(data, dict) or not isinstance(data.get("story"), str):
        raise ValueError("storyがない")
    out = {"story": clean(data["story"])}
    if out["story"] and out["story"][-1] not in ENDS:  # 最後の文が途切れていたら、その前までにする
        cut = max(out["story"].rfind(c) for c in "。！？") + 1
        if cut >= STORY_MIN:
            out["story"] = out["story"][:cut]
    if kind != "end":
        out["story"] = shorten(out["story"], STORY_FIT)
    bad = problem(out["story"], ENDING_MAX if kind == "end" else STORY_MAX)
    if bad:
        raise ValueError(f"story: {bad}")
    if not re.search(r"[ぁ-ん]", out["story"]):
        raise ValueError("story: 日本語の文になっていない")
    if out["story"][-1] not in ENDS:
        raise ValueError("story: 文が途中で終わっている")
    if out["story"] in previous:
        raise ValueError("story: 前の場面と同じ。話を先へ進める")
    for key in {"first": ["goal"], "end": ["title"]}.get(kind, []):
        if not isinstance(data.get(key), str):
            raise ValueError(f"{key}がない")
        out[key] = clean(data[key]).rstrip("。")
        bad = problem(out[key], 25 if key == "goal" else TITLE_MAX)
        if bad and key == "title":
            out[key] = "きみの冒険"  # 題名だけのために、結末を丸ごと作り直さない
        elif bad:
            raise ValueError(f"{key}: {bad}")
    if kind != "end":
        choices = data.get("choices")
        if not isinstance(choices, list) or len(choices) != 3 or not all(isinstance(c, str) for c in choices):
            raise ValueError("choicesが3つない")
        out["choices"] = [clean(c).rstrip("。") for c in choices]
        for c in out["choices"]:
            bad = problem(c, CHOICE_MAX)
            if bad:
                raise ValueError(f"choicesの「{c}」: {bad}")
        if len(set(out["choices"])) < 3:
            raise ValueError("choicesに同じものがある")
    return out


RULES = "storyは2文、70文字以内。choicesは目的に近づくための具体的な行動を3つ、各12文字以内。「帰る」「待つ」は入れない。"


def first_prompt(world, words):
    return (
        f"舞台: {WORLDS[world]}。お題: 「{words[0]}」と「{words[1]}」。\n"
        f"第1場面(全{TOTAL}場面)。まずお題から、きみの目的を1つ考えて、goalに20文字以内で書く。"
        "storyでは、きみがその目的でここに来たことと、目の前の様子を書く。\n" + RULES
    )


def need_of(scene, coins=0):
    """コインを使ったあとの、成功に必要な目。"""
    return max(NEED_MIN, DICE[scene] - coins)


def next_prompt(scene, goal, choice, roll, wins, used=(), coins=0):
    """選んだ結果から、scene番目の場面を頼む文を作る。rollはサイコロを振らなければ0。usedは前に出した選択肢。"""
    lines = [f"きみは「{choice}」を選んだ。"]
    last = ""
    if roll:
        need = need_of(scene - 1, coins)
        if roll >= need:
            lines[0] += f"サイコロの目は{roll}で、成功。"
            last = f"いちばん大事: storyの1文目は、「{choice}」が成功して、よい結果になった様子にする。"
        else:
            lines[0] += f"サイコロの目は{roll}で、失敗。"
            last = f"いちばん大事: storyの1文目は、「{choice}」が失敗して、困ったことになった様子にする。ほしいものは手に入らない。"
    if scene < TOTAL:
        lines.append(f"第{scene}場面(全{TOTAL}場面)。{STAGES[scene]}目的は「{goal}」。")
        lines.append(RULES + (f"次の選択肢はもう使わない: {'、'.join(used)}。" if used else ""))
    else:
        how = "目的がかなう、明るい結末" if wins >= 2 else "目的は半分しかかなわないが、大切なものを得る結末"
        lines.append(
            f"最後の第{TOTAL}場面。目的「{goal}」がどうなったかをはっきり書き、{how}にする。"
            "storyは3文、100文字以内。titleには、この冒険の題名を12文字以内で書く。choicesは書かない。"
        )
    return "\n".join(lines + [last] if last else lines)


SCORE_SYSTEM = "あなたは冒険ゲームの採点係です。主人公の行動が、目的に近づくものだったかを公平に採点します。"
COMMENT_MAX = 40
SCORE_SCHEMA = _schema(
    marks={"type": "array", "items": {"type": "integer", "enum": [0, 1, 2]}, "minItems": TOTAL - 1, "maxItems": TOTAL - 1},
    comment=_TEXT,
)


def score_prompt(goal, stories, chosen):
    lines = [f"主人公の目的: {goal}"]
    for i, (story, choice) in enumerate(zip(stories, chosen), 1):
        lines.append(f"場面{i}: {story}\n行動{i}: {choice}")
    lines.append(
        f"marksに、行動1から行動{TOTAL - 1}までの点を順に書く。2=目的に近づく行動、1=どちらともいえない、"
        "0=目的から遠ざかる、逃げる、あきらめる行動。結果の運のよさではなく、行動の選び方だけを見る。"
        "commentには、選び方をほめるか、次へのヒントになるひとことを、小学生にもわかる日本語で30文字以内で書く。"
    )
    return "\n".join(lines)


def choice_points(marks):
    """選び方の点。満点は40。"""
    return round(sum(marks) * 40 / (2 * (TOTAL - 1)))


def parse_score(raw):
    try:
        data = json.loads(raw)
    except ValueError:
        raise ValueError("JSONの形が崩れている") from None
    marks = data.get("marks") if isinstance(data, dict) else None
    if not isinstance(marks, list) or len(marks) != TOTAL - 1 or not all(type(m) is int and 0 <= m <= 2 for m in marks):
        raise ValueError(f"marksは0から2の数を{TOTAL - 1}個")
    comment = clean(data["comment"]) if isinstance(data.get("comment"), str) else ""
    if problem(comment, COMMENT_MAX):  # ひとことだけのために採点し直さない
        comment = "最後までよくがんばりました。"
    return {"marks": marks, "comment": comment}


def ask_until_ok(ask, messages, schema, check, kind, log=lambda **k: None, clock=time.monotonic):
    """Ollamaに書かせ、checkが通るまで作り直す。askは (messages, schema, 秒) を受けて文字列を返す。"""
    start = clock()
    extra = []
    for attempt in range(1, TRIES + 1):
        left = BUDGET_S - (clock() - start)
        if attempt > 1 and left < MIN_TRY_S:
            break
        t = clock()
        raw = ask(messages + extra, schema, left)
        try:
            out = check(raw)
        except ValueError as e:
            log(kind=kind, attempt=attempt, seconds=clock() - t, rejected=str(e), raw=raw)
            # だめだった返事そのものは見せない。見せると、同じ間違いを写すことが多かった
            extra = [{"role": "user", "content": f"注意: {e}。これを守って、新しく書く。"}]
            continue
        log(kind=kind, attempt=attempt, seconds=clock() - t)
        return out
    raise AdventureError("bad_reply", 502)


def write_scene(ask, messages, kind, previous=(), log=lambda **k: None, clock=time.monotonic):
    schema = {"first": FIRST_SCHEMA, "scene": SCENE_SCHEMA, "end": END_SCHEMA}[kind]
    return ask_until_ok(ask, messages, schema, lambda raw: parse(raw, kind, previous), kind, log, clock)


class Session:
    """1つの話。save() の内容だけで、続きから作り直せる。"""

    FIELDS = ("sid", "world", "messages", "goal", "used_choices", "scene", "wins", "rolls", "chosen", "view",
              "last_move", "pending", "score")

    def __init__(self, sid, world):
        self.sid, self.world = sid, world
        self.lock = threading.Lock()
        self.used = time.monotonic()
        self.messages = []
        self.goal = ""
        self.used_choices = []
        self.scene = 0
        self.wins = 0
        self.rolls = []        # 振った目。失敗は負の数
        self.chosen = []       # 選んだ行動
        self.view = None       # 今の場面として返した内容
        self.last_move = None  # 今の場面に来たときの操作。同じ依頼が届いたら作り直さずに返す
        self.pending = None    # サイコロを振ったのに、まだ次の場面ができていない操作。振り直しを防ぐ
        self.score = None

    def save(self):
        return {k: getattr(self, k) for k in self.FIELDS}

    @classmethod
    def load(cls, data):
        s = cls(data["sid"], data["world"])
        for k in cls.FIELDS:
            setattr(s, k, data[k])
        for k in ("last_move", "pending"):  # コインが無かったころの保存
            if getattr(s, k) and len(getattr(s, k)) == 3:
                getattr(s, k).append(0)
        if s.world not in WORLDS or not 1 <= s.scene <= TOTAL or s.view["sid"] != s.sid:
            raise ValueError("保存の中身がおかしい")
        return s

    def stories(self):
        return [json.loads(m["content"])["story"] for m in self.messages if m["role"] == "assistant"]

    def advance(self, ask, log, choice=None, roll=0, coins=0):
        """次の場面を作る。失敗したら何も変えないので、同じ操作をもう一度試せる。"""
        scene = self.scene + 1
        kind = "first" if scene == 1 else "end" if scene == TOTAL else "scene"
        ok = bool(roll) and roll >= need_of(self.scene, coins)
        wins = self.wins + ok
        if kind == "first":
            action = None
            prompt = first_prompt(self.world, random.sample(WORDS, 2))
        else:
            action = self.view["choices"][choice]
            prompt = next_prompt(scene, self.goal, action, roll, wins, self.used_choices, coins)
        user = {"role": "user", "content": prompt}
        messages = [{"role": "system", "content": SYSTEM}, *self.messages, user]
        out = write_scene(ask, messages, kind, self.stories(), log)
        self.messages += [user, {"role": "assistant", "content": json.dumps(out, ensure_ascii=False)}]
        self.goal = out.get("goal", self.goal)
        self.scene, self.wins = scene, wins
        self.used_choices = (self.used_choices + out.get("choices", []))[-6:]
        if action:
            self.chosen.append(action)
        if roll:
            self.rolls.append(roll if ok else -roll)
        self.view = {
            "sid": self.sid, "world": self.world, "scene": scene, "total": TOTAL, "goal": self.goal,
            "story": out["story"], "choices": out.get("choices", []), "title": out.get("title", ""),
            "need": DICE.get(scene, 0), "rolls": self.rolls[:],
        }
        return self.view

    def rate(self, ask, log):
        """結末のあとに1回だけ採点する。サイコロ60点、選び方40点。"""
        if not self.score:
            messages = [{"role": "system", "content": SCORE_SYSTEM},
                        {"role": "user", "content": score_prompt(self.goal, self.stories(), self.chosen)}]
            out = ask_until_ok(ask, messages, SCORE_SCHEMA, parse_score, "score", log)
            dice, choice = self.wins * DICE_POINTS, choice_points(out["marks"])
            self.score = {"total": dice + choice, "dice": dice, "choice": choice, "comment": out["comment"]}
        return self.score


class Adventures:
    """話を預かる。一番新しい話だけを、1場面ごとにファイルへ保存する。fileがNoneなら保存しない。"""

    MAX = 8
    IDLE_S = 3600

    def __init__(self, ask, log=lambda **k: None, file=None, judge=None, new_id=lambda: f"{random.getrandbits(64):016x}"):
        self.ask, self.judge, self.log, self.file, self.new_id = ask, judge or ask, log, file, new_id
        self.sessions = {}
        self.latest = None  # 保存してある話
        self.lock = threading.Lock()
        if file and file.exists():
            try:
                self.latest = Session.load(json.loads(file.read_text("utf8")))
                self.sessions[self.latest.sid] = self.latest
            except (ValueError, KeyError, TypeError, AttributeError, OSError):
                log(save="読めないので使わない")

    def _write(self):
        if not self.file:
            return
        if not self.latest:
            self.file.unlink(missing_ok=True)
            return
        # 途中で止まっても前の保存が壊れないように、別のファイルに書いてから置き換える
        temp = self.file.with_suffix(".tmp")
        with os.fdopen(os.open(temp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w", encoding="utf8") as f:
            json.dump(self.latest.save(), f, ensure_ascii=False)
        os.replace(temp, self.file)

    def _keep(self, s):
        with self.lock:
            if self.latest is s:
                self._write()

    def _unfinished(self):
        return self.latest if self.latest and self.latest.scene < TOTAL else None

    def saved(self):
        """中断した話。なければNone。"""
        with self.lock:
            s = self._unfinished()
            if not s:
                return None
            pending = s.pending and {"choice": s.pending[1], "roll": s.pending[2], "coins": s.pending[3]}
            return {**s.view, "pending": pending}

    def drop(self, sid):
        with self.lock:
            self.sessions.pop(sid if isinstance(sid, str) else None, None)
            if self.latest and self.latest.sid == sid:
                self.latest = None
                self._write()

    def start(self, world, replace=False):
        """中断した話があるのに replace が無ければ断る。前の話は、新しい話の1場面目ができてから消す。"""
        if world not in WORLDS:
            raise AdventureError("bad_request")
        with self.lock:
            if self._unfinished() and not replace:
                raise AdventureError("has_save", 409)
        s = Session(self.new_id(), world)
        view = s.advance(self.ask, self.log)
        with self.lock:
            now = time.monotonic()
            for k in [k for k, v in self.sessions.items() if now - v.used > self.IDLE_S]:
                del self.sessions[k]
            while len(self.sessions) >= self.MAX:
                del self.sessions[min(self.sessions, key=lambda k: self.sessions[k].used)]
            self.sessions[s.sid] = self.latest = s
            self._write()
        return view

    def _get(self, sid):
        with self.lock:
            s = self.sessions.get(sid)
            if not s and self.latest and self.latest.sid == sid:  # 長く中断していた話
                s = self.sessions[sid] = self.latest
        if not s:
            raise AdventureError("gone", 410)
        s.used = time.monotonic()
        return s

    def next(self, sid, scene, choice, roll=0, coins=0):
        if type(sid) is not str or any(type(v) is not int for v in (scene, choice, roll, coins)):
            raise AdventureError("bad_request")
        if not 0 <= choice <= 2 or not 1 <= scene < TOTAL or not (1 <= roll <= 6 if scene in DICE else roll == 0):
            raise AdventureError("bad_request")
        if not 0 <= coins <= COINS_MAX or (coins and (scene not in DICE or DICE[scene] - coins < NEED_MIN)):
            raise AdventureError("bad_request")
        s = self._get(sid)
        move = [scene, choice, roll, coins]
        with s.lock:  # 同じ依頼が重なったら、先の1つが終わるまで待つ
            if s.last_move == move:
                return s.view
            if s.scene != scene or (s.pending and s.pending != move):
                raise AdventureError("stale", 409)
            if roll and not s.pending:
                s.pending = move
                self._keep(s)
            view = s.advance(self.ask, self.log, choice, roll, coins)
            s.last_move, s.pending = move, None
            self._keep(s)
            return view

    def score(self, sid):
        s = self._get(sid if isinstance(sid, str) else "")
        with s.lock:
            if s.scene != TOTAL:
                raise AdventureError("stale", 409)
            out = s.rate(self.judge, self.log)
            self._keep(s)
            return out
