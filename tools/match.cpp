// カードゲームの相手の強さを、PCで対戦させて測る。
// c++ -std=gnu++11 -O2 -Ilib/Cards tools/match.cpp lib/Cards/*.cpp -o runs/match && runs/match 試合数 2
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
// samples が 0 ならでたらめ。0番だけ a、ほかは b
static void ttj(int players, int games, int a, int b) {
  int win = 0, draw = 0, big = 0; long sum = 0;
  for (int i = 0; i < games; ++i) {
    TwoTenJack g;
    g.start(players, i % 3, i / 3 % players, rnd);
    while (!g.over()) {
      if (g.trickDone()) { g.collect(); continue; }
      const int s = g.turn() ? b : a;
      g.play(s ? g.think(rnd, s) : pick(g.legal(), rnd));
    }
    int tops = 0;
    for (int p = 0; p < players; ++p) tops += g.place(p) == 1;
    const bool top = g.place(0) == 1;
    win += top && tops == 1; draw += top && tops > 1; big += top && g.points(0) >= 20; sum += g.points(0);
  }
  printf("ツーテンジャック%d人 %d対%d: %d戦 %d勝 %d分、20点以上%d、平均%.1f点\n", players, a, b, games, win, draw, big, (double)sum / games);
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
// 引数は 試合数と、測る組(2人、4人のツーテンジャックなら 2 か 4、大富豪なら d)。組ごとに同時に動かせる
int main(int, char** v) {
  const int n = atoi(v[1]);
  if (v[2][0] == 'd') { dai(n, 1, 1); dai(n, 10, 1); dai(n, 30, 1); return 0; }
  const int p = atoi(v[2]);
  ttj(p, n, 0, 0); ttj(p, n, 24, 0); ttj(p, n, 24, 24); ttj(p, n, 0, 24);
}
