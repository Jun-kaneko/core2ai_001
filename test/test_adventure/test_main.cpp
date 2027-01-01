#include <unity.h>

#include "Dice.h"
#include "Layout.h"
#include "Quest.h"

void setUp() {}
void tearDown() {}

static const std::string kScene =
    "{\"sid\":\"a\",\"scene\":1,\"total\":8,\"goal\":\"宝\",\"story\":\"着いた。\",\"choices\":[\"進む\",\"戻る\",\"話す\"],\"title\":\"\",\"need\":0,\"wins\":0}";

static std::string replace(std::string s, const std::string& a, const std::string& b) {
  return s.replace(s.find(a), a.size(), b);
}

static Page pageAt(int scene, int need = 0) {
  Page p;
  p.sid = "a";
  p.scene = scene;
  p.total = 8;
  p.need = need;
  p.story = "話";
  if (scene < 8) p.choices = {"進む", "戻る", "話す"};
  return p;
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
  Page p;
  TEST_ASSERT_TRUE(parseReply(kScene, p) == Fault::None);
  check("戻る", p.choices[1]);
  TEST_ASSERT_FALSE(p.ending());
  const char* broken[] = {"", "{", "[]", "{}", "null", "<html>"};
  for (auto b : broken) TEST_ASSERT_TRUE(parseReply(b, p) == Fault::Broken);
  TEST_ASSERT_TRUE(parseReply(replace(kScene, "\"話す\"", "3"), p) == Fault::Broken);
  TEST_ASSERT_TRUE(parseReply(replace(kScene, ",\"話す\"", ""), p) == Fault::Broken);
  TEST_ASSERT_TRUE(parseReply(replace(kScene, "\"scene\":1", "\"scene\":9"), p) == Fault::Broken);
  TEST_ASSERT_TRUE(parseReply(replace(kScene, "\"scene\":1", "\"scene\":8"), p) == Fault::Broken);  // 結末に選択肢
  TEST_ASSERT_TRUE(parseReply("{\"error\":\"bad_key\"}", p) == Fault::BadKey);
  TEST_ASSERT_TRUE(parseReply("{\"error\":\"?\"}", p) == Fault::Other);
  check("a", p.sid);  // 失敗しても、前の内容は残る
}

void test_whole_quest() {
  Quest q;
  Order o;
  q.begin(2);
  TEST_ASSERT_TRUE(q.takeOrder(o));
  TEST_ASSERT_FALSE(q.takeOrder(o));
  check("{\"world\":\"yokai\"}", o.body());
  q.receive(o.id, Fault::None, pageAt(1));
  for (int scene = 1; scene < 8; ++scene) {
    TEST_ASSERT_TRUE(q.at() == Quest::At::Reading);
    q.choose(1);
    if (q.page().need) {
      TEST_ASSERT_TRUE(q.at() == Quest::At::Rolling);
      TEST_ASSERT_FALSE(q.takeOrder(o));
      q.settle(scene);
    }
    TEST_ASSERT_TRUE(q.takeOrder(o));
    TEST_ASSERT_EQUAL(scene, o.scene);
    TEST_ASSERT_EQUAL(q.page().need ? scene : 0, o.roll);
    q.receive(o.id, Fault::None, pageAt(scene + 1, scene + 1 == 2 || scene + 1 == 4 ? 3 : 0));
  }
  TEST_ASSERT_TRUE(q.at() == Quest::At::Ending);
  TEST_ASSERT_EQUAL(2, q.rolls().size());
  TEST_ASSERT_EQUAL(-2, q.rolls()[0]);
  TEST_ASSERT_EQUAL(4, q.rolls()[1]);
}

void test_retry_keeps_roll() {
  Quest q;
  Order a, b;
  q.begin(0);
  q.takeOrder(a);
  q.receive(a.id, Fault::None, pageAt(1, 4));
  q.choose(2);
  q.settle(5);
  q.takeOrder(a);
  q.receive(a.id, Fault::Timeout, Page());
  TEST_ASSERT_TRUE(q.at() == Quest::At::Failed);
  check("話す", q.chosen());
  q.retry();
  TEST_ASSERT_TRUE(q.takeOrder(b));
  check(a.body().c_str(), b.body());
  q.receive(a.id, Fault::None, pageAt(2));  // 前の依頼の返事は使わない
  TEST_ASSERT_TRUE(q.at() == Quest::At::Waiting);
  q.receive(b.id, Fault::None, pageAt(3));  // 違う場面
  TEST_ASSERT_TRUE(q.fault() == Fault::Broken);
  q.retry();
  q.takeOrder(b);
  q.receive(b.id, Fault::Gone, Page());
  q.retry();
  TEST_ASSERT_TRUE(q.at() == Quest::At::Failed);  // 続きがなければ、最初からだけ
}

void test_quit_drops_reply() {
  Quest q;
  Order o;
  q.begin(0);
  q.takeOrder(o);
  q.quit();
  q.receive(o.id, Fault::None, pageAt(1));
  TEST_ASSERT_TRUE(q.at() == Quest::At::Title);
  q.begin(1);
  q.receive(o.id, Fault::None, pageAt(1));
  TEST_ASSERT_TRUE(q.at() == Quest::At::Waiting);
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
  RUN_TEST(test_quit_drops_reply);
  RUN_TEST(test_dice);
  RUN_TEST(test_dice_is_fair);
  return UNITY_END();
}
