#pragma once
#include "Cards.h"

// 2人のツーテンジャック。0が人、1がCore2
class TwoTenJack {
 public:
  void start(int trump, int leader, cards::Random random);

  int trump() const { return _trump; }
  cards::Set hand(int player) const { return _hand[player]; }
  int stock() const { return _stockLeft; }
  int turn() const { return _turn; }
  int leader() const { return _leader; }
  int played(int player) const { return _played[player]; }  // 場に出した札。なければ -1
  int points(int player) const { return _points[player]; }
  bool trickDone() const { return _played[0] >= 0 && _played[1] >= 0; }
  int trickWinner() const;
  bool over() const { return !_hand[0] && !_hand[1] && !trickDone(); }

  cards::Set legal() const;  // 今の番の人が出せる札
  bool play(int card);
  void collect();            // 場の2枚を勝った人が取り、1枚ずつ引く

  // 今の番の人の手を選ぶ。相手の手札と山札の順は見ない
  int think(cards::Random random, int samples) const;

  static int value(int card, int trump);
  static bool beats(int second, int first, int trump);  // あとに出した札が勝つか

 private:
  int quick(cards::Random random) const;  // 先読みの中で使う、速い選び方
  void drawCards();

  int8_t _stock[52];
  int _stockLeft = 0;
  cards::Set _hand[2] = {0, 0};
  cards::Set _seen = 0;  // 場に出た札
  int _played[2] = {-1, -1};
  int _points[2] = {0, 0};
  int _trump = 0, _turn = 0, _leader = 0;
};
