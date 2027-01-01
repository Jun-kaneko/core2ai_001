"""物語の進行、Ollamaへの指示文、返事の検査。通信には触れないので、そのままテストできる。"""
import json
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
STORY_FIT = 80    # 20ドットの字で5行。超えたら文の切れ目で短くする
STORY_MAX = 110   # 切れなければ16ドットの字で出す。これを超えたら作り直す
STORY_MIN = 30    # 短くした結果がこれより短ければ、切らずに残す
ENDING_MAX = 140  # 結末は選択肢がないので、長めでよい
CHOICE_MAX = 17   # 16ドットの字で1行
TITLE_MAX = 14
ENDS = "。！？」…"   # 文の終わりとして認める字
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


def next_prompt(scene, goal, choice, roll, wins, used=()):
    """選んだ結果から、scene番目の場面を頼む文を作る。rollはサイコロを振らなければ0。usedは前に出した選択肢。"""
    lines = [f"きみは「{choice}」を選んだ。"]
    last = ""
    if roll:
        need = DICE[scene - 1]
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


def write_scene(ask, messages, kind, previous=(), log=lambda **k: None, clock=time.monotonic):
    """Ollamaに1場面を書かせ、検査に通るまで作り直す。askは (messages, schema, 秒) を受けて文字列を返す。"""
    schema = {"first": FIRST_SCHEMA, "scene": SCENE_SCHEMA, "end": END_SCHEMA}[kind]
    start = clock()
    extra = []
    for attempt in range(1, TRIES + 1):
        left = BUDGET_S - (clock() - start)
        if attempt > 1 and left < MIN_TRY_S:
            break
        t = clock()
        raw = ask(messages + extra, schema, left)
        try:
            out = parse(raw, kind, previous)
        except ValueError as e:
            log(kind=kind, attempt=attempt, seconds=clock() - t, rejected=str(e), raw=raw)
            # だめだった返事そのものは見せない。見せると、同じ間違いを写すことが多かった
            extra = [{"role": "user", "content": f"注意: {e}。これを守って、この場面を新しく書く。"}]
            continue
        log(kind=kind, attempt=attempt, seconds=clock() - t)
        return out
    raise AdventureError("bad_reply", 502)


class Session:
    def __init__(self, sid, world):
        self.sid, self.world = sid, world
        self.lock = threading.Lock()
        self.used = time.monotonic()
        self.messages = []
        self.goal = ""
        self.used_choices = []
        self.scene = 0
        self.wins = 0
        self.view = None      # 今の場面として返した内容
        self.last_move = None  # 今の場面に来たときの操作。同じ依頼が届いたら作り直さずに返す

    def advance(self, ask, log, choice=None, roll=0):
        """次の場面を作る。失敗したら何も変えないので、同じ操作をもう一度試せる。"""
        scene = self.scene + 1
        kind = "first" if scene == 1 else "end" if scene == TOTAL else "scene"
        wins = self.wins + (1 if roll and roll >= DICE[self.scene] else 0)
        if kind == "first":
            prompt = first_prompt(self.world, random.sample(WORDS, 2))
        else:
            prompt = next_prompt(scene, self.goal, self.view["choices"][choice], roll, wins, self.used_choices)
        user = {"role": "user", "content": prompt}
        previous = [m["content"] for m in self.messages if m["role"] == "assistant"]
        previous = [json.loads(p)["story"] for p in previous]
        messages = [{"role": "system", "content": SYSTEM}, *self.messages, user]
        out = write_scene(ask, messages, kind, previous, log)
        self.messages += [user, {"role": "assistant", "content": json.dumps(out, ensure_ascii=False)}]
        self.goal = out.get("goal", self.goal)
        self.scene, self.wins = scene, wins
        self.used_choices = (self.used_choices + out.get("choices", []))[-6:]
        self.view = {
            "sid": self.sid, "scene": scene, "total": TOTAL, "goal": self.goal,
            "story": out["story"], "choices": out.get("choices", []), "title": out.get("title", ""),
            "need": DICE.get(scene, 0), "wins": wins,
        }
        return self.view


class Adventures:
    """遊んでいる途中の話を預かる。メモリーにだけ置くので、中継プログラムを止めると消える。"""

    MAX = 8
    IDLE_S = 3600

    def __init__(self, ask, log=lambda **k: None, new_id=lambda: f"{random.getrandbits(64):016x}"):
        self.ask, self.log, self.new_id = ask, log, new_id
        self.sessions = {}
        self.lock = threading.Lock()

    def start(self, world):
        if world not in WORLDS:
            raise AdventureError("bad_request")
        s = Session(self.new_id(), world)
        view = s.advance(self.ask, self.log)
        with self.lock:
            now = time.monotonic()
            for k in [k for k, v in self.sessions.items() if now - v.used > self.IDLE_S]:
                del self.sessions[k]
            while len(self.sessions) >= self.MAX:
                del self.sessions[min(self.sessions, key=lambda k: self.sessions[k].used)]
            self.sessions[s.sid] = s
        return view

    def next(self, sid, scene, choice, roll=0):
        if type(sid) is not str or any(type(v) is not int for v in (scene, choice, roll)):
            raise AdventureError("bad_request")
        if not 0 <= choice <= 2 or not 1 <= scene < TOTAL or not (1 <= roll <= 6 if scene in DICE else roll == 0):
            raise AdventureError("bad_request")
        with self.lock:
            s = self.sessions.get(sid)
        if not s:
            raise AdventureError("gone", 410)
        move = (scene, choice, roll)
        with s.lock:  # 同じ依頼が重なったら、先の1つが終わるまで待つ
            s.used = time.monotonic()
            if s.last_move == move:
                return s.view
            if s.scene != scene:
                raise AdventureError("stale", 409)
            view = s.advance(self.ask, self.log, choice, roll)
            s.last_move = move
            return view
