#include "Quest.h"

#include <ArduinoJson.h>

const World kWorlds[kWorldCount] = {
    {"sea", "海底の都"}, {"sky", "雲の島"}, {"yokai", "妖怪の山"},
    {"desert", "砂の王国"}, {"space", "宇宙基地"}, {"museum", "夜の博物館"},
};

FaultText describe(Fault f) {
  switch (f) {
    case Fault::NoSettings: return {"Wi-Fiの設定がありません", "secrets.hを書いて、入れ直してください"};
    case Fault::Wifi: return {"Wi-Fiにつながりません", "名前とパスワード、2.4GHzかを確かめます"};
    case Fault::NoRelay: return {"中継プログラムが見つかりません", "PCで動いているか確かめます"};
    case Fault::Timeout: return {"返事が届きません", "時間がかかりすぎました"};
    case Fault::BadKey: return {"合言葉が違います", "中継プログラムとCore2の設定を確かめます"};
    case Fault::OllamaDown: return {"Ollamaが動いていません", "PCでOllamaを起動してください"};
    case Fault::OllamaSlow: return {"Ollamaの返事が遅すぎます", "PCがいそがしいのかもしれません"};
    case Fault::NoModel: return {"AIのモデルがありません", "PCにモデルを入れてください"};
    case Fault::BadReply: return {"話がうまく書けませんでした", "もう一度書いてもらいます"};
    case Fault::Busy: return {"中継プログラムが混みあっています", "少し待って、もう一度試します"};
    case Fault::Gone: return {"話の続きがなくなりました", "ほかの冒険を始めたのかもしれません"};
    case Fault::Broken: return {"返事の形が崩れていました", "もう一度たのんでみます"};
    default: return {"うまくいきませんでした", "もう一度試してください"};
  }
}

static Fault faultOf(const std::string& code) {
  if (code == "bad_key") return Fault::BadKey;
  if (code == "ollama_down") return Fault::OllamaDown;
  if (code == "ollama_slow") return Fault::OllamaSlow;
  if (code == "no_model") return Fault::NoModel;
  if (code == "bad_reply") return Fault::BadReply;
  if (code == "busy") return Fault::Busy;
  if (code == "has_save") return Fault::HasSave;
  if (code == "gone" || code == "stale") return Fault::Gone;
  return Fault::Other;
}

static Fault parsePage(JsonVariantConst doc, Page& page) {
  if (!doc["sid"].is<const char*>() || !doc["story"].is<const char*>() || !doc["world"].is<const char*>() ||
      !doc["scene"].is<int>() || !doc["total"].is<int>() || !doc["choices"].is<JsonArrayConst>())
    return Fault::Broken;
  Page p;
  p.sid = doc["sid"].as<const char*>();
  p.story = doc["story"].as<const char*>();
  p.goal = doc["goal"] | "";
  p.title = doc["title"] | "";
  p.scene = doc["scene"];
  p.total = doc["total"];
  p.need = doc["need"] | 0;
  p.world = -1;
  for (int i = 0; i < kWorldCount; ++i)
    if (doc["world"] == kWorlds[i].id) p.world = i;
  for (JsonVariantConst c : doc["choices"].as<JsonArrayConst>()) {
    if (!c.is<const char*>()) return Fault::Broken;
    p.choices.push_back(c.as<const char*>());
  }
  for (JsonVariantConst r : doc["rolls"].as<JsonArrayConst>()) p.rolls.push_back(r | 0);
  const bool last = p.scene == p.total;
  if (p.sid.empty() || p.story.empty() || p.world < 0 || p.total < 1 || p.total > 20 || p.scene < 1 ||
      p.scene > p.total || p.need < 0 || p.need > 6 || p.choices.size() != (last ? 0u : 3u))
    return Fault::Broken;
  const JsonVariantConst pending = doc["pending"];
  if (!pending.isNull()) {
    p.pendingChoice = pending["choice"] | -1;
    p.pendingRoll = pending["roll"] | 0;
    p.pendingCoins = pending["coins"] | 0;
    if (p.pendingChoice < 0 || p.pendingChoice > 2 || p.pendingRoll < 1 || p.pendingRoll > 6 || !p.need || p.pendingCoins < 0 || p.need - p.pendingCoins < 2) return Fault::Broken;
  }
  page = p;
  return Fault::None;
}

Fault parseReply(Order::Kind kind, const std::string& json, Reply& reply) {
  JsonDocument doc;
  if (deserializeJson(doc, json) || !doc.is<JsonObject>()) return Fault::Broken;
  if (doc["error"].is<const char*>()) return faultOf(doc["error"].as<const char*>());
  switch (kind) {
    case Order::Kind::Drop: return Fault::None;
    case Order::Kind::Saved:
      if (!doc["saved"].is<JsonObject>()) return doc.as<JsonObjectConst>().size() == 1 && doc["saved"].isNull() ? Fault::None : Fault::Broken;
      reply.hasSave = true;
      return parsePage(doc["saved"], reply.page);
    case Order::Kind::Score:
      if (!doc["total"].is<int>() || !doc["dice"].is<int>() || !doc["choice"].is<int>()) return Fault::Broken;
      reply.score.total = doc["total"];
      reply.score.dice = doc["dice"];
      reply.score.choice = doc["choice"];
      reply.score.comment = doc["comment"] | "";
      return reply.score.total >= 0 && reply.score.total <= 100 ? Fault::None : Fault::Broken;
    default: return parsePage(doc, reply.page);
  }
}

const char* Order::path() const {
  static const char* const k[] = {"/start", "/next", "/score", "/saved", "/drop"};
  return k[(int)kind];
}

std::string Order::body() const {
  JsonDocument doc;
  doc.to<JsonObject>();
  if (kind == Kind::Start) {
    doc["world"] = kWorlds[world].id;
    doc["replace"] = replace;
  } else if (kind != Kind::Saved) {
    doc["sid"] = sid;
  }
  if (kind == Kind::Next) {
    doc["scene"] = scene;
    doc["choice"] = choice;
    doc["roll"] = roll;
    doc["coins"] = coins;
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}

std::string Quest::chosen() const {
  return _order.kind == Order::Kind::Next && _order.choice < (int)_page.choices.size() ? _page.choices[_order.choice] : "";
}

int Quest::push(Order o) {
  o.id = ++_lastId;
  _queue.push_back(o);
  return o.id;
}

void Quest::send() {
  _order.id = push(_order);
  _fault = Fault::None;
  _at = At::Waiting;
}

void Quest::checkSave() {
  Order o;
  o.kind = Order::Kind::Saved;
  _savedId = push(o);
  _save = Save::Checking;
}

void Quest::begin(int world, bool replace) {
  if (_at != At::Title || world < 0 || world >= kWorldCount) return;
  _askReplace = -1;
  if (_save == Save::Found && !replace) {
    _askReplace = world;
    return;
  }
  _order = Order();
  _order.world = world;
  _order.replace = replace;
  _page = Page();
  _rolls.clear();
  _scored = false;
  send();
}

void Quest::resume() {
  if (_at != At::Title || _save != Save::Found) return;
  // 届かなかった依頼に出た目があれば、それを使う。なければ中継プログラムが覚えている目
  const Order last = _order;
  const bool unsent = last.kind == Order::Kind::Next && last.roll && last.sid == _saved.sid && last.scene == _saved.scene;
  _page = _saved;
  _rolls = _page.rolls;
  _scored = false;
  _order = Order();
  _order.world = _page.world;
  _at = At::Reading;
  const int roll = _page.pendingRoll ? _page.pendingRoll : unsent ? last.roll : 0;
  if (!roll) return;
  choose(_page.pendingRoll ? _page.pendingChoice : last.choice);
  setCoins(_page.pendingRoll ? _page.pendingCoins : last.coins);
  settle(roll);
}

int Quest::maxCoins() const {
  const int n = _page.need - 2;
  return n < 0 ? 0 : n > 2 ? 2 : n;
}

void Quest::setCoins(int n) {
  if (_at == At::Rolling && n >= 0 && n <= maxCoins()) _order.coins = n;
}

void Quest::choose(int i) {
  if (_at != At::Reading || i < 0 || i >= (int)_page.choices.size()) return;
  _order.kind = Order::Kind::Next;
  _order.sid = _page.sid;
  _order.scene = _page.scene;
  _order.choice = i;
  _order.roll = 0;
  _order.coins = 0;
  if (_page.need) _at = At::Rolling;
  else send();
}

void Quest::settle(int roll) {
  if (_at != At::Rolling || roll < 1 || roll > 6) return;
  _order.roll = roll;
  _rolls.push_back(roll >= need() ? roll : -roll);
  send();
}

void Quest::retry() {
  if (_at == At::Failed && canRetry()) send();
}

void Quest::suspend() { _at = At::Title; }  // 出した依頼はそのまま進み、中継プログラムが残す

void Quest::drop(const std::string& sid) {
  Order o;
  o.kind = Order::Kind::Drop;
  o.sid = sid;
  push(o);
}

void Quest::discard() {
  if (_page.sid.empty()) _dropStartId = _order.id;  // まだ名前のない話は、届いてから消す
  else drop(_page.sid);
  _order = Order();
  _at = At::Title;
}

void Quest::askScore() {
  Order o;
  o.kind = Order::Kind::Score;
  o.sid = _page.sid;
  _scoreFault = Fault::None;
  _scoreId = push(o);
}

void Quest::showScore() {
  if (_at == At::Ending) _at = At::Score;
}

void Quest::retryScore() {
  if (!_scored && _scoreFault != Fault::None && _scoreFault != Fault::Gone) askScore();
}

bool Quest::takeOrder(Order& out) {
  if (_queue.empty()) return false;
  out = _queue.front();
  _queue.erase(_queue.begin());
  return true;
}

void Quest::receive(const Order& order, Fault f, const Reply& r) {
  switch (order.kind) {
    case Order::Kind::Drop: return;
    case Order::Kind::Saved:
      if (order.id != _savedId) return;
      _save = f != Fault::None ? Save::Unknown : r.hasSave ? Save::Found : Save::None;
      if (_save == Save::Found) _saved = r.page;
      return;
    case Order::Kind::Score:
      if (order.id != _scoreId) return;
      _scoreFault = f;
      _scored = f == Fault::None;
      if (_scored) _score = r.score;
      return;
    default: break;
  }
  if (order.id == _dropStartId && f == Fault::None) {
    drop(r.page.sid);
    if (_at == At::Title) checkSave();
    return;
  }
  if (_at != At::Waiting || order.id != _order.id) return;  // 離れたあとに届いた返事は捨てる
  if (f == Fault::HasSave) {  // 前にたずねたときは、つながらなくてわからなかった
    _at = At::Title;
    _askReplace = order.world;
    return;
  }
  // 頼んだ場面と違うものが届いたら、形の崩れと同じに扱う
  if (f == Fault::None && r.page.scene != (order.kind == Order::Kind::Start ? 1 : order.scene + 1)) f = Fault::Broken;
  _fault = f;
  if (f != Fault::None) {
    _at = At::Failed;
    return;
  }
  _page = r.page;
  _rolls = _page.rolls;
  _at = _page.ending() ? At::Ending : At::Reading;
  if (_at == At::Ending) askScore();  // 結末を読んでいる間に採点してもらう
}
