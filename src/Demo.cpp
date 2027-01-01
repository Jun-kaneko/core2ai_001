// 仮の物語。Wi-Fiも中継プログラムもなしで、画面と操作を確かめる。
#ifdef DEMO
#include <Arduino.h>

#include "Link.h"

namespace link_ {
namespace {

struct Scene {
  const char* story;
  const char* choices[3];
};
constexpr int kTotal = 8;
const Scene kScenes[kTotal] = {
    {"きみは、忘れ物の帽子を探しに来た。暗い道の先で、小さな明かりがゆらゆらとゆれている。", {"明かりを追う", "足あとを調べる", "大声で呼ぶ"}},
    {"道の先に、古い橋があった。橋の向こうから「早くおいで」と声がする。", {"橋を走ってわたる", "橋の下をのぞく", "声に返事をする"}},
    {"橋をわたると、しゃべるカエルに出会った。カエルは、帽子を見たと言う。", {"カエルに道を聞く", "お礼に歌う", "いっしょに行く"}},
    {"急に霧が出て、道が消えてしまった。カエルは「風の音を聞いて」とささやいた。", {"風の音を追いかける", "石を投げてみる", "霧の中へ進む"}},
    {"霧の中に、小さな家があった。家の主は、帽子を大切な友だちだと思っている。", {"友だちの話を聞く", "帽子の絵を見せる", "お茶をもらう"}},
    {"帽子は高い塔の上にあった。塔の階段は、ところどころくずれている。", {"階段をかけ上がる", "ロープを使って壁を登っていく", "風にのってとぶ"}},
    {"塔の上で、帽子がきみを待っていた。家の主は、さびしそうに下から見上げている。", {"帽子をゆずる", "また来ると約束する", "新しい帽子を編む"}},
    {"きみは家の主と、また会う約束をした。帽子は風にのって、ふわりときみの頭にもどってきた。帰り道、カエルの歌がずっと聞こえていた。", {nullptr, nullptr, nullptr}},
};
constexpr uint32_t kWaitMs = 4000;  // gemma2:9bの2場面目からと同じくらい

std::vector<Order> orders;
uint32_t since = 0;
Page current;  // 電源を切ると消える
Fault failNext = Fault::None;

}  // namespace

void begin() {}
void failOnce(Fault f) { failNext = f; }

void send(const Order& o) {
  if (orders.empty()) since = millis();
  orders.push_back(o);
}

bool receive(Order& order, Fault& fault, Reply& reply) {
  if (orders.empty()) return false;
  const Order::Kind kind = orders[0].kind;
  const bool quick = kind == Order::Kind::Saved || kind == Order::Kind::Drop;
  if (millis() - since < (quick ? 200 : kWaitMs)) return false;
  order = orders[0];
  orders.erase(orders.begin());
  since = millis();
  fault = Fault::None;
  reply = Reply();
  if (!quick && failNext != Fault::None) {
    fault = failNext;
    failNext = Fault::None;
    return true;
  }
  if (kind == Order::Kind::Drop) {
    current = Page();
  } else if (kind == Order::Kind::Saved) {
    reply.hasSave = current.scene > 0 && !current.ending();
    reply.page = current;
  } else if (kind == Order::Kind::Score) {
    for (int r : current.rolls) reply.score.dice += r > 0 ? 20 : 0;
    reply.score.choice = 31;
    reply.score.total = reply.score.dice + reply.score.choice;
    reply.score.comment = "カエルの話をよく聞いたのがよかったね！次は橋の下も見てみよう。";
  } else {
    const int i = kind == Order::Kind::Start ? 0 : order.scene;
    Page p;
    if (i) p.rolls = current.rolls;
    if (order.roll) p.rolls.push_back(order.roll >= current.need - order.coins ? order.roll : -order.roll);
    p.sid = "demo";
    p.world = i ? current.world : order.world;
    p.scene = i + 1;
    p.total = kTotal;
    p.goal = "忘れ物の帽子を見つける";
    p.need = p.scene == 2 ? 3 : p.scene == 4 || p.scene == 6 ? 4 : 0;
    p.story = kScenes[i].story;
    p.title = p.scene == kTotal ? "風にのった帽子" : "";
    for (auto c : kScenes[i].choices)
      if (c) p.choices.push_back(c);
    reply.page = current = p;
  }
  return true;
}

const char* status() { return ""; }

}  // namespace link_
#endif
