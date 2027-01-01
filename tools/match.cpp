// カードゲームの相手の強さを、PCで対戦させて測る。
// c++ -std=gnu++11 -O2 -Ilib/Cards tools/match.cpp lib/Cards/*.cpp -o runs/match && runs/match 試合数
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "Daifugo.h"
#include "TwoTenJack.h"
using namespace cards;
static uint64_t seed = 88172645463325252ull;
static uint32_t rnd() {
  seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
  return seed >> 16;
}
// samples が 0 ならでたらめ
static void ttj(int games, int a, int b) {
  int win = 0, draw = 0, big = 0; long sum = 0;
  for (int i = 0; i < games; ++i) {
    TwoTenJack g;
    g.start(i % 3, i / 3 % 2, rnd);
    while (!g.over()) {
      if (g.trickDone()) { g.collect(); continue; }
      const int s = g.turn() ? b : a;
      g.play(s ? g.think(rnd, s) : pick(g.legal(), rnd));
    }
    win += g.points(0) > 0; draw += !g.points(0); big += g.points(0) >= 20; sum += g.points(0);
  }
  printf("ツーテンジャック %d対%d: %d戦 %d勝 %d分、20点以上%d、平均%.1f点\n", a, b, games, win, draw, big, (double)sum / games);
}
static void dai(int games, int a, int b) {
  int place[5] = {};
  for (int i = 0; i < games; ++i) {
    Daifugo g;
    g.deal(rnd);
    while (!g.over()) g.play(g.think(rnd, g.turn() ? b : a));
    ++place[g.place(0)];
  }
  printf("大富豪 %d対%d: %d戦 大富豪%d 富豪%d 貧民%d 大貧民%d\n", a, b, games, place[1], place[2], place[3], place[4]);
}
int main(int, char** v) {
  const int n = atoi(v[1]);
  ttj(n, 1, 0); ttj(n, 20, 0); ttj(n, 60, 0); ttj(n, 60, 20); ttj(n, 20, 20);
  dai(n, 1, 1); dai(n, 12, 1); dai(n, 30, 1); dai(n, 30, 12);
}
