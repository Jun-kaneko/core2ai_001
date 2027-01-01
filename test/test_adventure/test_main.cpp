#include <unity.h>

#include "Dice.h"
#include "Layout.h"
#include "Quest.h"

void setUp() {}
void tearDown() {}

static const std::string kScene =
    "{\"sid\":\"a\",\"world\":\"sky\",\"scene\":1,\"total\":8,\"goal\":\"宝\",\"story\":\"着いた。\",\"choices\":[\"進む\",\"戻る\",\"話す\"],\"title\":\"\",\"need\":0,\"rolls\":[3,-1]}";

typedef Order::Kind Kind;

static std::string replace(std::string s, const std::string& a, const std::string& b) {
  return s.replace(s.find(a), a.size(), b);
}

static Reply pageAt(int scene, int need = 0) {
  Reply r;
  Page& p = r.page;
  p.sid = "a";
  p.scene = scene;
  p.total = 8;
  p.need = need;
  p.story = "話";
  if (scene < 8) p.choices = {"進む", "戻る", "話す"};
  return r;
}

static Order take(Quest& q, Kind kind) {
  Order o;
  TEST_ASSERT_TRUE(q.takeOrder(o));
  TEST_ASSERT_EQUAL((int)kind, (int)o.kind);
  return o;
}

static void nothing(Quest& q) {
  Order o;
  TEST_ASSERT_FALSE(q.takeOrder(o));
}

static void check(const char* want, const std::string& got) { TEST_ASSERT_EQUAL_STRING(want, got.c_str()); }

void test_wrap() {
  auto l = layout::wrap("あいうえおかきく", 4);
  TEST_ASSERT_EQUAL(2, l.size());
  check("あいうえ", l[0]);
  l = layout::wrap("あいうえ。おか", 4);  // 「。」は行の頭に来ない
  check("あいう", l[0]);
  check("え。おか", l[1]);
  l = layout::wrap("あいう「えお」", 4);  // 「は行の終わりに残らない
  check("あいう", l[0]);
  check("「えお」", l[1]);
  l = layout::wrap("ab1234", 2);
  check("ab12", l[0]);
  TEST_ASSERT_EQUAL(0, layout::wrap("", 4).size());
  TEST_ASSERT_TRUE(layout::wrap("。。。。。。。。", 3).size() >= 2);  // 終わらなくならない
  layout::wrap("\xe3\x81", 3);                                          // 途中で切れた文字でも壊れない
}

void test_wrap_keeps_all() {
  const std::string s = "きみは「海王」に会った。！？それは、ゆっくりと消えていった…";
  for (int w = 1; w < 20; ++w) {
    std::string all;
    for (const auto& l : layout::wrap(s, w)) all += l;
    check(s.c_str(), all);
  }
}

void test_head() {
  check("あい", layout::head("あいう", 2));
  check("あいう", layout::head("あいう", 9));
  TEST_ASSERT_EQUAL(3, layout::length("あaう"));
  TEST_ASSERT_EQUAL(5, layout::width("あaう"));
}

void test_parse() {
  Reply r;
  TEST_ASSERT_TRUE(parseReply(Kind::Next, kScene, r) == Fault::None);
  check("戻る", r.page.choices[1]);
  TEST_ASSERT_EQUAL(1, r.page.world);
  TEST_ASSERT_EQUAL(-1, r.page.rolls[1]);
  TEST_ASSERT_FALSE(r.page.ending());
  const char* broken[] = {"", "{", "[]", "{}", "null", "<html>"};
  for (auto b : broken)
    for (Kind k : {Kind::Start, Kind::Next, Kind::Score, Kind::Saved}) {
      if (k == Kind::Saved && std::string(b) == "{}") continue;
      TEST_ASSERT_TRUE(parseReply(k, b, r) == Fault::Broken);
    }
  TEST_ASSERT_TRUE(parseReply(Kind::Saved, "{}", r) == Fault::Broken);
  TEST_ASSERT_TRUE(parseReply(Kind::Next, replace(kScene, "\"話す\"", "3"), r) == Fault::Broken);
  TEST_ASSERT_TRUE(parseReply(Kind::Next, replace(kScene, ",\"話す\"", ""), r) == Fault::Broken);
  TEST_ASSERT_TRUE(parseReply(Kind::Next, replace(kScene, "\"scene\":1", "\"scene\":9"), r) == Fault::Broken);
  TEST_ASSERT_TRUE(parseReply(Kind::Next, replace(kScene, "\"scene\":1", "\"scene\":8"), r) == Fault::Broken);  // 結末に選択肢
  TEST_ASSERT_TRUE(parseReply(Kind::Next, replace(kScene, "sky", "moon"), r) == Fault::Broken);
  TEST_ASSERT_TRUE(parseReply(Kind::Next, "{\"error\":\"bad_key\"}", r) == Fault::BadKey);
  TEST_ASSERT_TRUE(parseReply(Kind::Next, "{\"error\":\"?\"}", r) == Fault::Other);
  check("a", r.page.sid);  // 失敗しても、前の内容は残る
}

void test_parse_saved_and_score() {
  Reply r;
  TEST_ASSERT_TRUE(parseReply(Kind::Saved, "{\"saved\":null}", r) == Fault::None);
  TEST_ASSERT_FALSE(r.hasSave);
  const std::string pending = replace(replace(kScene, "\"need\":0", "\"need\":3"), "\"sid\"", "\"pending\":{\"choice\":2,\"roll\":5},\"sid\"");
  TEST_ASSERT_TRUE(parseReply(Kind::Saved, "{\"saved\":" + pending + "}", r) == Fault::None);
  TEST_ASSERT_TRUE(r.hasSave);
  TEST_ASSERT_EQUAL(5, r.page.pendingRoll);
  TEST_ASSERT_TRUE(parseReply(Kind::Saved, "{\"saved\":" + replace(pending, ":5}", ":7}") + "}", r) == Fault::Broken);
  TEST_ASSERT_TRUE(parseReply(Kind::Score, "{\"total\":71,\"dice\":40,\"choice\":31,\"comment\":\"よい\"}", r) == Fault::None);
  TEST_ASSERT_EQUAL(71, r.score.total);
  check("よい", r.score.comment);
  TEST_ASSERT_TRUE(parseReply(Kind::Score, "{\"total\":71}", r) == Fault::Broken);
}

void test_whole_quest() {
  Quest q;
  q.begin(2);
  Order o = take(q, Kind::Start);
  nothing(q);
  check("{\"world\":\"yokai\",\"replace\":false}", o.body());
  q.receive(o, Fault::None, pageAt(1));
  for (int scene = 1; scene < 8; ++scene) {
    TEST_ASSERT_TRUE(q.at() == Quest::At::Reading);
    q.choose(1);
    if (q.page().need) {
      TEST_ASSERT_TRUE(q.at() == Quest::At::Rolling);
      nothing(q);
      q.settle(scene);
    }
    o = take(q, Kind::Next);
    TEST_ASSERT_EQUAL(scene, o.scene);
    TEST_ASSERT_EQUAL(q.page().need ? scene : 0, o.roll);
    q.receive(o, Fault::None, pageAt(scene + 1, scene + 1 == 2 || scene + 1 == 4 ? 3 : 0));
  }
  TEST_ASSERT_TRUE(q.at() == Quest::At::Ending);
  // 結末と同時に採点を頼む。失敗したら、もう一度頼める
  o = take(q, Kind::Score);
  check("{\"sid\":\"a\"}", o.body());
  q.showScore();
  TEST_ASSERT_TRUE(q.at() == Quest::At::Score);
  q.retryScore();
  nothing(q);
  q.receive(o, Fault::BadReply, Reply());
  TEST_ASSERT_FALSE(q.scored());
  q.retryScore();
  Order again = take(q, Kind::Score);
  Reply r;
  r.score.total = 71;
  q.receive(o, Fault::None, Reply());  // 古い返事
  TEST_ASSERT_FALSE(q.scored());
  q.receive(again, Fault::None, r);
  TEST_ASSERT_TRUE(q.scored());
  TEST_ASSERT_EQUAL(71, q.score().total);
  q.suspend();
  nothing(q);
}

void test_retry_keeps_roll() {
  Quest q;
  q.begin(0);
  Order a = take(q, Kind::Start);
  q.receive(a, Fault::None, pageAt(1, 4));
  q.choose(2);
  q.settle(5);
  a = take(q, Kind::Next);
  q.receive(a, Fault::Timeout, Reply());
  TEST_ASSERT_TRUE(q.at() == Quest::At::Failed);
  check("話す", q.chosen());
  q.retry();
  Order b = take(q, Kind::Next);
  check(a.body().c_str(), b.body());
  q.receive(a, Fault::None, pageAt(2));  // 前の依頼の返事は使わない
  TEST_ASSERT_TRUE(q.at() == Quest::At::Waiting);
  q.receive(b, Fault::None, pageAt(3));  // 違う場面
  TEST_ASSERT_TRUE(q.fault() == Fault::Broken);
  q.retry();
  b = take(q, Kind::Next);
  q.receive(b, Fault::Gone, Reply());
  q.retry();
  TEST_ASSERT_TRUE(q.at() == Quest::At::Failed);  // 続きがなければ、最初からだけ
}

static void found(Quest& q, Reply r) {
  q.checkSave();
  Order o = take(q, Kind::Saved);
  TEST_ASSERT_TRUE(q.save() == Quest::Save::Checking);
  r.hasSave = true;
  q.receive(o, Fault::None, r);
  TEST_ASSERT_TRUE(q.save() == Quest::Save::Found);
}

void test_suspend_and_resume() {
  Quest q;
  q.begin(3);
  Order o = take(q, Kind::Start);
  TEST_ASSERT_FALSE(q.canSuspend());
  Reply r = pageAt(1);
  r.page.world = 3;
  q.receive(o, Fault::None, r);
  TEST_ASSERT_TRUE(q.canSuspend());
  q.choose(0);
  q.suspend();  // 待っている間に中断しても、依頼は届ける
  o = take(q, Kind::Next);
  q.receive(o, Fault::None, pageAt(2));
  TEST_ASSERT_TRUE(q.at() == Quest::At::Title);
  r = pageAt(2, 4);
  r.page.world = 3;
  found(q, r);
  q.resume();
  TEST_ASSERT_TRUE(q.at() == Quest::At::Reading);
  TEST_ASSERT_EQUAL(3, q.world());
  TEST_ASSERT_EQUAL(2, q.page().scene);
  nothing(q);
}

void test_resume_keeps_roll() {
  Quest q;
  Reply r = pageAt(4, 4);
  r.page.rolls = {-1};
  found(q, r);
  q.resume();
  q.choose(1);
  q.settle(2);
  Order a = take(q, Kind::Next);
  q.receive(a, Fault::NoRelay, Reply());
  q.suspend();
  found(q, r);  // 中継プログラムに目が届いていなくても、Core2が覚えている
  q.resume();
  Order b = take(q, Kind::Next);
  check(a.body().c_str(), b.body());
  TEST_ASSERT_EQUAL(2, q.rolls().size());

  Quest fresh;  // 電源を切ったあと。中継プログラムが覚えている
  r.page.pendingChoice = 2;
  r.page.pendingRoll = 1;
  found(fresh, r);
  fresh.resume();
  TEST_ASSERT_TRUE(fresh.at() == Quest::At::Waiting);
  b = take(fresh, Kind::Next);
  TEST_ASSERT_EQUAL(1, b.roll);
  TEST_ASSERT_EQUAL(2, b.choice);
}

void test_coins() {
  Quest q;
  Reply r = pageAt(4, 4);
  found(q, r);
  q.resume();
  q.setCoins(1);  // サイコロの場面でなければ使えない
  TEST_ASSERT_EQUAL(0, q.coins());
  q.choose(0);
  TEST_ASSERT_EQUAL(2, q.maxCoins());
  q.setCoins(3);
  TEST_ASSERT_EQUAL(0, q.coins());
  q.setCoins(2);
  TEST_ASSERT_EQUAL(2, q.need());
  q.settle(2);
  Order a = take(q, Kind::Next);
  TEST_ASSERT_EQUAL(2, a.coins);
  TEST_ASSERT_EQUAL(2, q.rolls()[0]);
  q.receive(a, Fault::NoRelay, Reply());
  q.suspend();
  found(q, r);
  q.resume();  // 目も枚数も、そのまま送り直す
  check(a.body().c_str(), take(q, Kind::Next).body());

  Quest fresh;
  r = pageAt(2, 3);
  r.page.pendingChoice = 0;
  r.page.pendingRoll = 1;
  r.page.pendingCoins = 1;
  found(fresh, r);
  fresh.resume();
  a = take(fresh, Kind::Next);
  TEST_ASSERT_EQUAL(1, a.coins);
  TEST_ASSERT_EQUAL(-1, fresh.rolls()[0]);  // 1の目は失敗
}

void test_replace_is_asked() {
  Quest q;
  found(q, pageAt(3));
  q.begin(5);
  nothing(q);
  TEST_ASSERT_EQUAL(5, q.askReplace());
  q.cancelReplace();
  TEST_ASSERT_EQUAL(-1, q.askReplace());
  q.begin(5, true);
  check("{\"world\":\"museum\",\"replace\":true}", take(q, Kind::Start).body());

  Quest offline;  // 保存があるとわからずに始めた
  offline.begin(4);
  Order o = take(offline, Kind::Start);
  offline.receive(o, Fault::HasSave, Reply());
  TEST_ASSERT_TRUE(offline.at() == Quest::At::Title);
  TEST_ASSERT_EQUAL(4, offline.askReplace());
}

void test_discard() {
  Quest q;
  q.begin(0);
  Order o = take(q, Kind::Start);
  q.discard();  // 1場面目を待っている間
  q.receive(o, Fault::None, pageAt(1));
  TEST_ASSERT_TRUE(q.at() == Quest::At::Title);
  check("{\"sid\":\"a\"}", take(q, Kind::Drop).body());
  take(q, Kind::Saved);
  q.receive(o, Fault::None, pageAt(1));

  Quest p;
  p.begin(0);
  o = take(p, Kind::Start);
  p.receive(o, Fault::None, pageAt(1));
  p.discard();
  check("{\"sid\":\"a\"}", take(p, Kind::Drop).body());
}

static uint32_t seed = 1;
static uint32_t rnd() {
  seed = seed * 1664525u + 1013904223u;
  return seed >> 12;  // この作り方の乱数は、下の桁が偏る
}

void test_dice() {
  Dice d(rnd);
  d.reset();
  d.update(3, 0);
  for (uint32_t t = 50; t < 3000; t += 50) d.update(1, t);
  TEST_ASSERT_TRUE(d.phase() == Dice::Phase::Ready);  // 1回ぶつけただけでは転がらない
  uint32_t t = 3000;
  for (; t < 5000; t += 50) d.update(t % 100 ? 2.5f : 0.2f, t);
  TEST_ASSERT_TRUE(d.phase() == Dice::Phase::Tumbling);  // 振っている間は止まらない
  for (; t < 5600; t += 50) d.update(1, t);
  TEST_ASSERT_TRUE(d.phase() == Dice::Phase::Done);
  const int face = d.face();
  TEST_ASSERT_TRUE(face >= 1 && face <= 6);
  TEST_ASSERT_FALSE(d.update(3, t));
  TEST_ASSERT_EQUAL(face, d.face());
}

void test_dice_is_fair() {
  int n[7] = {};
  Dice d(rnd);
  for (int i = 0; i < 6000; ++i) {
    d.reset();
    d.poke(0);
    d.update(1, 2000);
    ++n[d.face()];
  }
  for (int f = 1; f <= 6; ++f) TEST_ASSERT_INT_WITHIN(150, 1000, n[f]);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_wrap);
  RUN_TEST(test_wrap_keeps_all);
  RUN_TEST(test_head);
  RUN_TEST(test_parse);
  RUN_TEST(test_whole_quest);
  RUN_TEST(test_retry_keeps_roll);
  RUN_TEST(test_parse_saved_and_score);
  RUN_TEST(test_suspend_and_resume);
  RUN_TEST(test_resume_keeps_roll);
  RUN_TEST(test_coins);
  RUN_TEST(test_replace_is_asked);
  RUN_TEST(test_discard);
  RUN_TEST(test_dice);
  RUN_TEST(test_dice_is_fair);
  return UNITY_END();
}
