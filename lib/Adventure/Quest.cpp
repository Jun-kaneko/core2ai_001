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
    case Fault::Gone: return {"話の続きがなくなりました", "中継プログラムが動かし直されたようです"};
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
  if (code == "gone" || code == "stale") return Fault::Gone;
  return Fault::Other;
}

Fault parseReply(const std::string& json, Page& page) {
  JsonDocument doc;
  if (deserializeJson(doc, json) || !doc.is<JsonObject>()) return Fault::Broken;
  if (doc["error"].is<const char*>()) return faultOf(doc["error"].as<const char*>());
  if (!doc["sid"].is<const char*>() || !doc["story"].is<const char*>() || !doc["scene"].is<int>() ||
      !doc["total"].is<int>() || !doc["choices"].is<JsonArray>())
    return Fault::Broken;
  Page p;
  p.sid = doc["sid"].as<const char*>();
  p.story = doc["story"].as<const char*>();
  p.goal = doc["goal"] | "";
  p.title = doc["title"] | "";
  p.scene = doc["scene"];
  p.total = doc["total"];
  p.need = doc["need"] | 0;
  p.wins = doc["wins"] | 0;
  for (JsonVariant c : doc["choices"].as<JsonArray>()) {
    if (!c.is<const char*>()) return Fault::Broken;
    p.choices.push_back(c.as<const char*>());
  }
  const bool last = p.scene == p.total;
  if (p.sid.empty() || p.story.empty() || p.total < 1 || p.total > 20 || p.scene < 1 || p.scene > p.total ||
      p.need < 0 || p.need > 6 || p.choices.size() != (last ? 0u : 3u))
    return Fault::Broken;
  page = p;
  return Fault::None;
}

std::string Order::body() const {
  JsonDocument doc;
  if (start) {
    doc["world"] = kWorlds[world].id;
  } else {
    doc["sid"] = sid;
    doc["scene"] = scene;
    doc["choice"] = choice;
    doc["roll"] = roll;
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}

std::string Quest::chosen() const {
  return !_order.start && _order.choice < (int)_page.choices.size() ? _page.choices[_order.choice] : "";
}

void Quest::send() {
  ++_order.id;
  _pending = true;
  _fault = Fault::None;
  _at = At::Waiting;
}

void Quest::begin(int world) {
  if (_at != At::Title || world < 0 || world >= kWorldCount) return;
  const int id = _order.id;
  _order = Order();
  _order.id = id;
  _order.world = world;
  _page = Page();
  _rolls.clear();
  send();
}

void Quest::choose(int i) {
  if (_at != At::Reading || i < 0 || i >= (int)_page.choices.size()) return;
  _order.start = false;
  _order.sid = _page.sid;
  _order.scene = _page.scene;
  _order.choice = i;
  _order.roll = 0;
  if (_page.need) _at = At::Rolling;
  else send();
}

void Quest::settle(int roll) {
  if (_at != At::Rolling || roll < 1 || roll > 6) return;
  _order.roll = roll;
  _rolls.push_back(roll >= _page.need ? roll : -roll);
  send();
}

void Quest::retry() {
  if (_at == At::Failed && canRetry()) send();
}

void Quest::quit() {
  _at = At::Title;
  _pending = false;
}

bool Quest::takeOrder(Order& out) {
  if (!_pending) return false;
  _pending = false;
  out = _order;
  return true;
}

void Quest::receive(int orderId, Fault f, const Page& p) {
  if (_at != At::Waiting || orderId != _order.id) return;  // やめたあとに届いた返事は捨てる
  // 頼んだ場面と違うものが届いたら、形の崩れと同じに扱う
  if (f == Fault::None && p.scene != (_order.start ? 1 : _order.scene + 1)) f = Fault::Broken;
  _fault = f;
  if (f != Fault::None) {
    _at = At::Failed;
    return;
  }
  _page = p;
  _at = p.ending() ? At::Ending : At::Reading;
}
