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

Order order;
bool waiting = false;
uint32_t sentAt = 0;
int wins = 0;
Fault failNext = Fault::None;

}  // namespace

void begin() {}
void hello() {}
void failOnce(Fault f) { failNext = f; }

void send(const Order& o) {
  order = o;
  waiting = true;
  sentAt = millis();
}

bool receive(int& orderId, Fault& fault, Page& page) {
  if (!waiting || millis() - sentAt < kWaitMs) return false;
  waiting = false;
  orderId = order.id;
  fault = failNext;
  failNext = Fault::None;
  if (fault != Fault::None) return true;
  const int i = order.start ? 0 : order.scene;
  if (order.start) wins = 0;
  if (order.roll >= 4) ++wins;
  page = Page();
  page.sid = "demo";
  page.scene = i + 1;
  page.total = kTotal;
  page.goal = "忘れ物の帽子を見つける";
  page.need = page.scene == 2 ? 3 : page.scene == 4 || page.scene == 6 ? 4 : 0;
  page.wins = wins;
  page.story = kScenes[i].story;
  page.title = page.scene == kTotal ? "風にのった帽子" : "";
  for (auto c : kScenes[i].choices)
    if (c) page.choices.push_back(c);
  return true;
}

const char* status() { return ""; }

}  // namespace link_
#endif
