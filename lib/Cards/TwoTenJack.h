#pragma once
#include "Cards.h"

// 2〜4人のツーテンジャック。0が人、ほかがCore2。全員が自分の点を競う
class TwoTenJack {
 public:
  static constexpr int kMaxPlayers = 4;
  void start(int players, int trump, int leader, cards::Random random);

  int players() const { return _players; }
  int trump() const { return _trump; }
  cards::Set hand(int player) const { return _hand[player]; }
  int stock() const { return _stockLeft; }
  int turn() const { return _turn; }
  int leader() const { return _leader; }
  int played(int player) const { return _played[player]; }  // 場に出した札。なければ -1
  int points(int player) const { return _points[player]; }
  bool trickDone() const { return _count == _players; }
  int trickWinner() const;       // 今の時点で一番強い札を出した人
  int trickValue() const;        // 場の札の点の合計
  bool over() const { return !_count && !_hand[0]; }
  int place(int player) const;   // 点の順位。同点なら同じ順位

  cards::Set legal() const;  // 今の番の人が出せる札
  bool play(int card);
  void collect();            // 場の札を勝った人が取り、1枚ずつ引く

  // 今の番の人の手を選ぶ。相手の手札と山札の順は見ない
  int think(cards::Random random, int samples) const;

  static int value(int card, int trump);
  static bool beats(int second, int first, int trump);  // あとに出した札が勝つか

 private:
  int quick(cards::Random random) const;  // 先読みの中で使う、速い選び方
  void drawCards();

  int8_t _stock[52];
  int _stockLeft = 0;
  cards::Set _hand[kMaxPlayers] = {};
  cards::Set _seen = 0;  // 場に出た札
  int _played[kMaxPlayers] = {-1, -1, -1, -1};
  int _points[kMaxPlayers] = {};
  int _players = 2, _count = 0;
  int _trump = 0, _turn = 0, _leader = 0;
};
