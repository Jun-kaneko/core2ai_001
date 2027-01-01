#include <unity.h>

#include <cstdio>
#include <initializer_list>

#include "Daifugo.h"
#include "TwoTenJack.h"

using namespace cards;
typedef Daifugo::Play Play;

void setUp() {}
void tearDown() {}

static uint64_t seed = 88172645463325252ull;
static uint32_t rnd() {
  seed ^= seed << 13;
  seed ^= seed >> 7;
  seed ^= seed << 17;
  return seed >> 16;
}

static Set of(std::initializer_list<int> c) {
  Set s = 0;
  for (int x : c) s |= only(x);
  return s;
}

void test_cards() {
  Set all = 0;
  for (int s = 0; s < 4; ++s)
    for (int r = 1; r <= 13; ++r) {
      const int c = make(r, s);
      TEST_ASSERT_EQUAL(r, rankOf(c));
      TEST_ASSERT_EQUAL(s, suitOf(c));
      all |= only(c);
    }
  TEST_ASSERT_TRUE(all == kDeck);
  TEST_ASSERT_EQUAL(12, powerOf(make(2, Club)));
  TEST_ASSERT_EQUAL(0, powerOf(make(3, Club)));
}

void test_ttj_values() {
  for (int trump = Club; trump <= Heart; ++trump) {
    int plus = 0, minus = 0;
    for (int c = 0; c < 52; ++c) {
      const int v = TwoTenJack::value(c, trump);
      (v > 0 ? plus : minus) += v;
    }
    TEST_ASSERT_EQUAL(55, plus);
    TEST_ASSERT_EQUAL(-55, minus);
  }
  TEST_ASSERT_EQUAL(-15, TwoTenJack::value(make(1, Spade), Heart));
  TEST_ASSERT_EQUAL(10, TwoTenJack::value(make(2, Heart), Heart));
  TEST_ASSERT_EQUAL(0, TwoTenJack::value(make(2, Club), Heart));
}

void test_ttj_strength() {
  const auto beats = [](int a, int b) { return TwoTenJack::beats(a, b, Heart); };
  TEST_ASSERT_TRUE(beats(make(1, Spade), make(1, Heart)));
  TEST_ASSERT_FALSE(beats(make(1, Heart), make(1, Spade)));
  TEST_ASSERT_TRUE(beats(make(2, Heart), make(1, Club)));
  TEST_ASSERT_TRUE(beats(make(1, Club), make(13, Club)));
  TEST_ASSERT_FALSE(beats(make(2, Club), make(3, Club)));
  TEST_ASSERT_FALSE(beats(make(1, Diamond), make(3, Club)));
}

// think を使う人と、でたらめに出す人の対戦
static int playTtj(int thinker, int samples) {
  TwoTenJack g;
  g.start(below(3, rnd), below(2, rnd), rnd);
  int tricks = 0;
  while (!g.over()) {
    if (g.trickDone()) {
      g.collect();
      ++tricks;
      TEST_ASSERT_EQUAL(count(g.hand(0)), count(g.hand(1)));
      continue;
    }
    const int c = g.turn() == thinker ? g.think(rnd, samples) : pick(g.legal(), rnd);
    TEST_ASSERT_TRUE(g.play(c));
    TEST_ASSERT_FALSE(g.play(c));
  }
  TEST_ASSERT_EQUAL(26, tricks);
  TEST_ASSERT_EQUAL(0, g.points(0) + g.points(1));
  return g.points(thinker);
}

void test_ttj_follow() {
  for (int i = 0; i < 300; ++i) {
    TwoTenJack g;
    g.start(Club, 0, rnd);
    TEST_ASSERT_TRUE(g.legal() == g.hand(0));
    const int lead = pick(g.legal(), rnd);
    g.play(lead);
    bool has = false;
    for (Set s = g.hand(1); s; s &= s - 1) has |= suitOf(lowest(s)) == suitOf(lead);
    for (Set s = g.legal(); s; s &= s - 1) TEST_ASSERT_TRUE(!has || suitOf(lowest(s)) == suitOf(lead));
  }
}

void test_ttj_strength_of_player() {
  int wins = 0, draws = 0;
  for (int i = 0; i < 300; ++i) {
    const int p = playTtj(i % 2, 20);
    wins += p > 0;
    draws += p == 0;
  }
  printf("ツーテンジャック: でたらめな相手に300戦 %d勝 %d分\n", wins, draws);
  TEST_ASSERT_TRUE(wins > 180);
}

// 手札を決めて始める。足りない分は、ほかの人に適当に配る
struct Table : Daifugo {
  static Daifugo with(Set mine) {
    Daifugo g;
    for (;;) {
      g.deal(rnd);
      if (g.turn() != 0) continue;
      *(Set*)&g = mine;  // _hand[0] は先頭にある
      return g;
    }
  }
};

void test_daifugo_shapes() {
  const int J = kJoker;
  const Set mine = of({make(3, Heart), make(4, Heart), make(5, Heart), make(7, Heart), make(9, Club), make(9, Spade),
                       make(2, Club), make(13, Heart), make(1, Heart), J});
  const Daifugo g = Table::with(mine);
  Play p;
  TEST_ASSERT_TRUE(g.hand(0) == mine);
  TEST_ASSERT_TRUE(g.fits(of({make(9, Club), make(9, Spade)}), p) && !p.run && p.size == 2);
  TEST_ASSERT_TRUE(g.fits(of({make(9, Club), make(9, Spade), J}), p) && !p.run && p.size == 3);
  TEST_ASSERT_TRUE(g.fits(of({make(3, Heart), make(4, Heart), make(5, Heart)}), p) && p.run && p.power == 0);
  TEST_ASSERT_TRUE(g.fits(of({make(5, Heart), make(7, Heart), J}), p) && p.run && p.power == 2);  // 間をうめる
  TEST_ASSERT_TRUE(g.fits(of({make(4, Heart), make(5, Heart), J}), p) && p.run && p.power == 1);  // 強いほうに置く
  TEST_ASSERT_TRUE(g.fits(of({make(13, Heart), make(1, Heart), J}), p) && p.run);
  TEST_ASSERT_FALSE(g.fits(of({make(3, Heart), make(4, Heart)}), p));
  TEST_ASSERT_FALSE(g.fits(of({make(3, Heart), make(4, Heart), make(9, Club)}), p));
  TEST_ASSERT_FALSE(g.fits(of({make(3, Heart), make(4, Heart), make(7, Heart)}), p));
  TEST_ASSERT_FALSE(g.fits(of({make(6, Heart)}), p));  // 持っていない
  TEST_ASSERT_FALSE(g.fits(0, p));
  TEST_ASSERT_TRUE(g.fits(of({J}), p) && p.power == 13);
}

static void must(Daifugo& g, Set s) {
  Play p;
  TEST_ASSERT_TRUE(g.fits(s, p));
  g.play(p);
}

void test_daifugo_eight_and_revolution() {
  Daifugo g = Table::with(of({make(8, Club), make(4, Club), make(4, Diamond), make(4, Heart), make(4, Spade), make(5, Club), make(6, Club)}));
  must(g, of({make(8, Club)}));
  TEST_ASSERT_TRUE(g.last().eight && g.turn() == 0 && !g.field().cards);  // 8切りで、続けて自分
  g.play(Play());
  TEST_ASSERT_EQUAL(0, g.turn());  // 場が空ならパスできない
  must(g, of({make(4, Club), make(4, Diamond), make(4, Heart), make(4, Spade)}));
  TEST_ASSERT_TRUE(g.revolution());
  while (g.field().cards) g.play(Play());
  TEST_ASSERT_EQUAL(0, g.turn());  // 全員パスで流れ、最後に出した人から
  must(g, of({make(6, Club)}));
  for (int i = 0; i < 2; ++i) g.play(Play());
  TEST_ASSERT_TRUE(g.revolution());
}

static void finish(Daifugo& g, int thinker, int samples) {
  int guard = 0;
  while (!g.over()) {
    TEST_ASSERT_TRUE(++guard < 1000);
    const Set before = g.hand(g.turn());
    const Play p = g.think(rnd, g.turn() == thinker ? samples : 1);
    if (p.cards) {
      Play q;
      TEST_ASSERT_TRUE(g.fits(p.cards, q));
    } else {
      TEST_ASSERT_TRUE(g.field().cards != 0);
    }
    const int me = g.turn();
    g.play(p);
    TEST_ASSERT_TRUE((g.hand(me) | p.cards) == before);
  }
  int seen = 0;
  for (int i = 0; i < 4; ++i) seen |= 1 << g.place(i);
  TEST_ASSERT_EQUAL(30, seen);
}

void test_daifugo_games_and_exchange() {
  Daifugo g;
  g.deal(rnd);
  int give[3] = {};
  for (int i = 0; i < 60; ++i) {
    finish(g, 0, 2);
    const int mine = g.place(0);
    int last = 0;
    for (int k = 0; k < 4; ++k)
      if (g.place(k) == 4) last = k;
    g.dealAgain(rnd);
    TEST_ASSERT_EQUAL(mine == 1 ? 2 : mine == 2 ? 1 : 0, g.giving());
    TEST_ASSERT_EQUAL(mine == 1 || mine == 4 ? 2 : 1, count(g.received()));
    TEST_ASSERT_EQUAL(last, g.turn());
    ++give[g.giving()];
    if (g.giving()) {
      Set s = 0;
      TEST_ASSERT_FALSE(g.give(s));
      for (Set h = g.hand(0); count(s) < g.giving(); h &= h - 1) s |= h & -h;
      TEST_ASSERT_TRUE(g.give(s));
    }
    Set all = 0;
    int n = 0;
    for (int k = 0; k < 4; ++k) {
      all |= g.hand(k);
      n += count(g.hand(k));
      TEST_ASSERT_TRUE(count(g.hand(k)) == 13 || count(g.hand(k)) == 14);
    }
    TEST_ASSERT_TRUE(all == (kDeck | only(kJoker)) && n == 53);
  }
  TEST_ASSERT_TRUE(give[0] && give[1] && give[2]);
}

void test_daifugo_strength() {
  int place[5] = {};
  const int kGames = 100;
  for (int i = 0; i < kGames; ++i) {
    Daifugo g;
    g.deal(rnd);
    finish(g, i % 4, 12);
    ++place[g.place(i % 4)];
  }
  printf("大富豪: 12通り読む1人と、1通りの3人で%d戦。大富豪%d 富豪%d 貧民%d 大貧民%d\n", kGames, place[1], place[2], place[3], place[4]);
  TEST_ASSERT_TRUE(place[1] > 30);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_cards);
  RUN_TEST(test_ttj_values);
  RUN_TEST(test_ttj_strength);
  RUN_TEST(test_ttj_follow);
  RUN_TEST(test_ttj_strength_of_player);
  RUN_TEST(test_daifugo_shapes);
  RUN_TEST(test_daifugo_eight_and_revolution);
  RUN_TEST(test_daifugo_games_and_exchange);
  RUN_TEST(test_daifugo_strength);
  return UNITY_END();
}
