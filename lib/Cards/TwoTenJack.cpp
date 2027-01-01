#include "TwoTenJack.h"

using namespace cards;

namespace {
constexpr int kSpadeAce = make(1, Spade);

int height(int card) { return (rankOf(card) + 11) % 13; }  // Aが12で一番強く、2が0
Set suitSet(int suit) { return (Set)0x1111111111111ull << suit; }
}  // namespace

int TwoTenJack::value(int card, int trump) {
  const int r = rankOf(card), s = suitOf(card);
  const bool big = r == 2 || r == 10 || r == 11, court = r == 1 || r >= 12;
  if (s == Spade) return r == 1 ? -15 : big ? -10 : court ? -5 : 0;
  if (s == trump) return big ? 10 : court ? 5 : 0;
  return r == 1 || r >= 10 ? 1 : 0;
}

bool TwoTenJack::beats(int second, int first, int trump) {
  if (first == kSpadeAce) return false;
  if (second == kSpadeAce) return true;
  if (suitOf(second) == suitOf(first)) return height(second) > height(first);
  return suitOf(second) == trump;
}

void TwoTenJack::start(int trump, int leader, Random random) {
  _trump = trump;
  _leader = _turn = leader;
  Set rest = kDeck;
  for (_stockLeft = 0; rest; ++_stockLeft) {
    const int c = pick(rest, random);
    _stock[_stockLeft] = c;
    rest &= ~only(c);
  }
  _hand[0] = _hand[1] = _seen = 0;
  _points[0] = _points[1] = 0;
  _played[0] = _played[1] = -1;
  for (int i = 0; i < 4; ++i) drawCards();
}

void TwoTenJack::drawCards() {
  for (int i = 0; i < 2 && _stockLeft; ++i) _hand[i ? 1 - _leader : _leader] |= only(_stock[--_stockLeft]);
}

Set TwoTenJack::legal() const {
  const Set hand = _hand[_turn];
  if (trickDone()) return 0;
  const int lead = _played[1 - _turn];
  if (lead < 0) return hand;
  const Set follow = hand & suitSet(suitOf(lead));
  return follow ? follow : hand;
}

bool TwoTenJack::play(int card) {
  if (card < 0 || card > 51 || !(legal() & only(card))) return false;
  _hand[_turn] &= ~only(card);
  _seen |= only(card);
  _played[_turn] = card;
  _turn = 1 - _turn;
  return true;
}

int TwoTenJack::trickWinner() const {
  return beats(_played[1 - _leader], _played[_leader], _trump) ? 1 - _leader : _leader;
}

void TwoTenJack::collect() {
  if (!trickDone()) return;
  const int w = trickWinner();
  _points[w] += value(_played[0], _trump) + value(_played[1], _trump);
  _played[0] = _played[1] = -1;
  _leader = _turn = w;
  drawCards();
}

int TwoTenJack::quick(Random random) const {
  const Set ok = legal();
  if (!(ok & (ok - 1))) return lowest(ok);
  const int lead = _played[1 - _turn];
  int best = -1, bestScore = -1000;
  for (Set s = ok; s; s &= s - 1) {
    const int c = lowest(s);
    const int v = value(c, _trump);
    int score;
    if (lead >= 0) {
      // あと出しは結果がわかる。取る点と、強い札を使う損を比べる
      const int sum = v + value(lead, _trump);
      score = (beats(c, lead, _trump) ? sum : -sum) * 4 - height(c) / 3 - (suitOf(c) == _trump ? 4 : 0);
    } else {
      score = -v * 2 - height(c) / 3 - (suitOf(c) == _trump ? 3 : 0);  // 点のある札を先に出すと取られやすい
      if (suitOf(c) == Spade && v < 0) score = height(c) >= 9 ? -20 : -2;
    }
    score = score * 8 + (int)below(16, random);
    if (score > bestScore || best < 0) best = c, bestScore = score;
  }
  return best;
}

int TwoTenJack::think(Random random, int samples) const {
  const Set ok = legal();
  if (!(ok & (ok - 1))) return lowest(ok);
  const int me = _turn;
  const Set unseen = kDeck & ~_seen & ~_hand[me];
  const int theirs = count(_hand[1 - me]);  // 枚数だけは見てわかる
  int32_t total[52] = {};
  for (int n = 0; n < samples; ++n) {
    // 見えていない札を想像で配り直し、出せる札をそれぞれ最後まで試す
    TwoTenJack world = *this;
    Set rest = unseen;
    world._hand[1 - me] = 0;
    for (int i = 0; i < theirs; ++i) {
      const int c = pick(rest, random);
      world._hand[1 - me] |= only(c);
      rest &= ~only(c);
    }
    for (int i = 0; i < _stockLeft; ++i) {
      const int c = pick(rest, random);
      world._stock[i] = c;
      rest &= ~only(c);
    }
    for (Set s = ok; s; s &= s - 1) {
      const int first = lowest(s);
      TwoTenJack w = world;
      w.play(first);
      while (!w.over()) {
        if (w.trickDone()) w.collect();
        else w.play(w.quick(random));
      }
      total[first] += w._points[me] - w._points[1 - me];
    }
  }
  int best = lowest(ok);
  for (Set s = ok; s; s &= s - 1)
    if (total[lowest(s)] > total[best]) best = lowest(s);
  return best;
}
