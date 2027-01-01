#pragma once
#include "Cards.h"

// 4人の大富豪。0が人、1〜3がCore2。ジョーカー1枚、複数出し、階段、革命、8切り
class Daifugo {
 public:
  static constexpr int kPlayers = 4;

  struct Play {
    cards::Set cards = 0;  // 空ならパス
    int8_t size = 0;
    int8_t power = 0;      // 階段なら一番下の札。ジョーカー1枚は13
    bool run = false;      // 階段
  };

  void deal(cards::Random random);  // 最初のゲーム。ダイヤの3を持つ人が親
  // 2回目から。前の順位に応じて札を交換し、大貧民が親になる。人が渡す札を選ぶときは giving() が枚数を返す
  void dealAgain(cards::Random random);
  int giving() const { return _giving; }
  bool give(cards::Set chosen);
  cards::Set received() const { return _received; }  // 交換で人がもらった札

  cards::Set hand(int player) const { return _hand[player]; }
  const Play& field() const { return _field; }
  int fieldBy() const { return _fieldBy; }
  bool revolution() const { return _revolution; }
  int turn() const { return _turn; }
  int place(int player) const { return _place[player]; }  // 1が大富豪、4が大貧民。0ならまだ
  bool over() const { return _finished == kPlayers; }

  // 選んだ札が今の場に出せるか。出せれば play に形を入れる
  bool fits(cards::Set chosen, Play& play) const;
  // 選びかけの札を含む、出せる組があるか
  bool partOfPlay(cards::Set chosen) const;
  cards::Set usable() const;             // 今の番の人の、どれかの組に使える札
  cards::Set suggest(int card) const;    // その札を含み、場の枚数にそろえた組。場が空か1枚なら、その札だけ
  void play(const Play& p);  // 空ならパス。場が空のときはパスできない
  struct Event {
    bool cleared = false, eight = false, revolution = false;
    int finished = -1;
  };
  const Event& last() const { return _last; }

  Play think(cards::Random random, int samples) const;  // ほかの人の手札は見ない

 private:
  static constexpr int kMaxPlays = 96;
  int list(cards::Set hand, Play* out) const;
  bool partOfPlay(cards::Set chosen, const Play* plays, int n) const;
  bool stronger(const Play& p) const;
  Play quick(cards::Random random) const;
  cards::Set strongest(int player, int n) const;
  cards::Set weakest(int player, int n) const;
  int next(int from) const;
  void begin(int leader);
  void clear(int leader);

  cards::Set _hand[kPlayers] = {};
  cards::Set _seen = 0;
  Play _field;
  int _fieldBy = 0, _turn = 0, _passes = 0, _finished = 0;
  int _place[kPlayers] = {};
  int _giving = 0, _giveTo = 0;
  cards::Set _received = 0;
  bool _revolution = false;
  Event _last;
};
