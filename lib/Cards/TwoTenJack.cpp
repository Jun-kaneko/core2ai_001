#include "TwoTenJack.h"

using namespace cards;

constexpr int TwoTenJack::kMaxPlayers;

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

void TwoTenJack::start(int players, int trump, int leader, Random random) {
  _players = players;
  _count = 0;
  _trump = trump;
  _leader = _turn = leader;
  Set rest = kDeck;
  for (_stockLeft = 0; rest; ++_stockLeft) {
    const int c = pick(rest, random);
    _stock[_stockLeft] = c;
    rest &= ~only(c);
  }
  _seen = 0;
  for (int i = 0; i < kMaxPlayers; ++i) _hand[i] = 0, _points[i] = 0, _played[i] = -1;
  for (int i = 0; i < 4; ++i) drawCards();
}

void TwoTenJack::drawCards() {
  for (int i = 0; i < _players && _stockLeft; ++i) _hand[(_leader + i) % _players] |= only(_stock[--_stockLeft]);
}

Set TwoTenJack::legal() const {
  const Set hand = _hand[_turn];
  if (trickDone()) return 0;
  if (!_count) return hand;
  const int lead = _played[_leader];
  const Set follow = hand & suitSet(suitOf(lead));
  return follow ? follow : hand;
}

bool TwoTenJack::play(int card) {
  if (card < 0 || card > 51 || !(legal() & only(card))) return false;
  _hand[_turn] &= ~only(card);
  _seen |= only(card);
  _played[_turn] = card;
  _turn = (_turn + 1) % _players;
  ++_count;
  return true;
}

int TwoTenJack::trickWinner() const {
  int best = _leader;
  for (int i = 1; i < _count; ++i) {
    const int p = (_leader + i) % _players;
    if (beats(_played[p], _played[best], _trump)) best = p;
  }
  return best;
}

int TwoTenJack::trickValue() const {
  int v = 0;
  for (int i = 0; i < _count; ++i) v += value(_played[(_leader + i) % _players], _trump);
  return v;
}

int TwoTenJack::place(int player) const {
  int p = 1;
  for (int i = 0; i < _players; ++i) p += _points[i] > _points[player];
  return p;
}

void TwoTenJack::collect() {
  if (!trickDone()) return;
  const int w = trickWinner();
  _points[w] += trickValue();
  for (int& c : _played) c = -1;
  _count = 0;
  _leader = _turn = w;
  drawCards();
}

int TwoTenJack::quick(Random random) const {
  const Set ok = legal();
  if (!(ok & (ok - 1))) return lowest(ok);
  const int top = _count ? _played[trickWinner()] : -1, table = trickValue();
  int best = -1, bestScore = -1000;
  for (Set s = ok; s; s &= s - 1) {
    const int c = lowest(s);
    const int v = value(c, _trump);
    int score;
    if (_count) {
      // 取る点と、強い札を使う損を比べる。あとに出す人のことは考えない
      const int sum = v + table;
      score = (beats(c, top, _trump) ? sum : -sum) * 4 - height(c) / 3 - (suitOf(c) == _trump ? 4 : 0);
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
  int32_t total[52] = {};
  for (int n = 0; n < samples; ++n) {
    // 見えていない札を想像で配り直し、出せる札をそれぞれ最後まで試す
    TwoTenJack world = *this;
    Set rest = unseen;
    for (int p = 0; p < _players; ++p) {
      if (p == me) continue;
      world._hand[p] = 0;
      for (int i = count(_hand[p]); i > 0; --i) {  // 枚数だけは見てわかる
        const int c = pick(rest, random);
        world._hand[p] |= only(c);
        rest &= ~only(c);
      }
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
      int rival = -100;  // 一番点の多い相手との差を広げる
      for (int p = 0; p < _players; ++p)
        if (p != me && w._points[p] > rival) rival = w._points[p];
      total[first] += w._points[me] - rival;
    }
  }
  int best = lowest(ok);
  for (Set s = ok; s; s &= s - 1)
    if (total[lowest(s)] > total[best]) best = lowest(s);
  return best;
}
