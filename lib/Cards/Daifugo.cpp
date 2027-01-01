#include "Daifugo.h"

using namespace cards;

constexpr int Daifugo::kPlayers;
constexpr int Daifugo::kMaxPlays;

namespace {
constexpr int kEight = 5;  // 8の強さ

Set sameRank(int power) { return (Set)15 << (power * 4); }

// 札を n 枚だけ残す
Set first(Set s, int n) {
  Set out = 0;
  for (; n > 0 && s; --n, s &= s - 1) out |= s & -s;
  return out;
}
}  // namespace

void Daifugo::begin(int leader) {
  _field = Play();
  _fieldBy = _turn = leader;
  _passes = _finished = 0;
  _revolution = false;
  _seen = 0;
  _last = Event();
  for (int& p : _place) p = 0;
}

static void dealTo(Set* hand, Random random) {
  Set rest = kDeck | only(kJoker);
  for (int i = 0; i < Daifugo::kPlayers; ++i) hand[i] = 0;
  for (int i = below(Daifugo::kPlayers, random); rest; ++i) {  // 1枚多い人も、くじで決める
    const int c = pick(rest, random);
    hand[i % Daifugo::kPlayers] |= only(c);
    rest &= ~only(c);
  }
}

void Daifugo::deal(Random random) {
  dealTo(_hand, random);
  _giving = 0;
  _received = 0;
  int leader = 0;
  for (int i = 0; i < kPlayers; ++i)
    if (_hand[i] & only(make(3, Diamond))) leader = i;
  begin(leader);
}

Set Daifugo::strongest(int player, int n) const {
  Set out = 0, h = _hand[player];
  for (; n > 0; --n) {
    const int c = 63 - __builtin_clzll(h);
    out |= only(c);
    h &= ~only(c);
  }
  return out;
}

Set Daifugo::weakest(int player, int n) const {
  // 1枚だけの弱い札から渡す
  Set out = 0;
  for (int pass = 0; pass < 2; ++pass)
    for (int p = 0; p < 13 && count(out) < n; ++p) {
      const Set s = _hand[player] & sameRank(p) & ~out;
      if (s && (pass || (count(s) == 1 && p != kEight && p < 9))) out |= first(s, n - count(out));
    }
  return out;
}

void Daifugo::dealAgain(Random random) {
  int who[kPlayers + 1] = {};
  for (int i = 0; i < kPlayers; ++i) who[_place[i]] = i;
  dealTo(_hand, random);
  _giving = 0;
  _received = 0;
  for (int n = 2; n >= 1; --n) {  // 大富豪と大貧民は2枚、富豪と貧民は1枚
    const int rich = who[3 - n], poor = who[2 + n];
    const Set up = strongest(poor, n), down = weakest(rich, n);
    _hand[poor] &= ~up;
    _hand[rich] |= up;
    if (rich == 0) {  // 人が渡す札は、人が選ぶ
      _received = up;
      _giving = n;
      _giveTo = poor;
      continue;
    }
    _hand[rich] &= ~down;
    _hand[poor] |= down;
    if (poor == 0) _received = down;
  }
  begin(who[4]);
}

bool Daifugo::give(Set chosen) {
  if (!_giving || count(chosen) != _giving || (chosen & ~_hand[0])) return false;
  _hand[0] &= ~chosen;
  _hand[_giveTo] |= chosen;
  _giving = 0;
  return true;
}

bool Daifugo::stronger(const Play& p) const {
  if (!_field.cards) return true;
  if (p.size != _field.size || p.run != _field.run) return false;
  if (p.power == 13 || _field.power == 13) return p.power == 13 && _field.power != 13;  // ジョーカー1枚
  return _revolution ? p.power < _field.power : p.power > _field.power;
}

bool Daifugo::fits(Set chosen, Play& play) const {
  const int n = count(chosen);
  if (!n || (chosen & ~_hand[_turn])) return false;
  Play p;
  p.cards = chosen;
  p.size = n;
  const bool joker = chosen >> kJoker & 1;
  const Set plain = chosen & ~only(kJoker);
  if (!plain) {
    p.power = 13;
    play = p;
    return stronger(p);
  }
  const int low = powerOf(lowest(plain));
  if (!(plain & ~sameRank(low))) {
    p.power = low;
    play = p;
    return stronger(p);
  }
  if (n < 3) return false;
  const int suit = suitOf(lowest(plain));
  p.run = true;
  // ジョーカーは間にも端にも使える。入る置き方のうち、強くなるものを選ぶ
  bool found = false;
  for (int i = 0; i <= 13 - n; ++i) {
    const int base = _revolution ? 13 - n - i : i;
    Set want = 0;
    for (int k = 0; k < n; ++k) want |= only((base + k) * 4 + suit);
    if ((plain & ~want) || count(want & ~plain) != (joker ? 1 : 0)) continue;
    p.power = base;
    if (stronger(p)) play = p, found = true;
  }
  return found;
}

int Daifugo::list(Set hand, Play* out) const {
  int n = 0;
  const bool joker = hand >> kJoker & 1;
  const auto add = [&](const Play& p) {
    if (n < kMaxPlays && stronger(p)) out[n++] = p;
  };
  const int want = _field.cards ? _field.size : 0;
  if (!_field.run) {
    for (int p = 0; p < 13; ++p) {
      const Set s = hand & sameRank(p);
      const int c = s ? count(s) : 0;
      for (int size = want ? want : 1; c && size <= (want ? want : c + joker); ++size) {
        if (size > c + joker) break;
        Play x;
        x.size = size;
        x.power = p;
        x.cards = size <= c ? first(s, size) : s | only(kJoker);
        add(x);
      }
    }
    if (joker && want <= 1) {
      Play x;
      x.size = 1;
      x.power = 13;
      x.cards = only(kJoker);
      add(x);
    }
  }
  if (!want || _field.run) {
    for (int suit = 0; suit < 4; ++suit)
      for (int base = 0; base < 11; ++base) {
        Set have = 0;
        int gaps = 0;
        for (int size = 1; base + size <= 13; ++size) {
          const Set c = only((base + size - 1) * 4 + suit);
          if (hand & c) have |= c;
          else if (++gaps > joker) break;
          if (size < 3 || (want && size != want)) continue;
          Play x;
          x.run = true;
          x.size = size;
          x.power = base;
          x.cards = gaps ? have | only(kJoker) : have;
          add(x);
        }
      }
  }
  return n;
}

bool Daifugo::partOfPlay(Set chosen, const Play* plays, int n) const {
  const Set hand = _hand[_turn], plain = chosen & ~only(kJoker);
  if (!chosen || (chosen & ~hand)) return false;
  const bool joker = hand >> kJoker & 1, withJoker = chosen != plain;
  Play p;
  p.size = 1;
  p.power = 13;
  if (!plain && stronger(p)) return true;
  if (!_field.run)
    for (p.power = 0; p.power < 13; ++p.power) {
      const Set same = hand & sameRank(p.power);
      if (!same || (plain & ~same)) continue;
      const int least = count(chosen) + (withJoker && !plain), most = count(same) + joker;
      p.size = _field.cards ? _field.size : least;
      if (p.size >= least && p.size <= most && stronger(p)) return true;
    }
  // ジョーカーは、組の中のまだ選んでいない札の代わりにもできる
  for (int i = 0; i < n; ++i)
    if (plays[i].run && !(plain & ~plays[i].cards) && (!withJoker || plays[i].size > count(plain))) return true;
  return false;
}

bool Daifugo::partOfPlay(Set chosen) const {
  Play plays[kMaxPlays];
  return partOfPlay(chosen, plays, list(_hand[_turn], plays));
}

Set Daifugo::usable() const {
  Play plays[kMaxPlays];
  const int n = list(_hand[_turn], plays);
  Set out = 0;
  for (Set s = _hand[_turn]; s; s &= s - 1)
    if (partOfPlay(s & -s, plays, n)) out |= s & -s;
  return out;
}

Set Daifugo::suggest(int card) const {
  const Set me = only(card), hand = _hand[_turn];
  if (!_field.cards || _field.size == 1 || card == kJoker) return me;
  if (!_field.run) {
    const Set others = hand & sameRank(powerOf(card)) & ~me;
    const Set s = me | first(others, _field.size - 1);
    return count(s) < _field.size ? s | (hand & only(kJoker)) : s;
  }
  Play plays[kMaxPlays];
  const int n = list(hand, plays);
  Set best = me;
  for (int i = 0; i < n; ++i)
    if ((plays[i].cards & me) && (best == me || (best >> kJoker & 1 && !(plays[i].cards >> kJoker & 1)))) best = plays[i].cards;
  return best;
}

int Daifugo::next(int from) const {
  for (int i = 1; i <= kPlayers; ++i)
    if (!_place[(from + i) % kPlayers]) return (from + i) % kPlayers;
  return from;
}

void Daifugo::clear(int leader) {
  _field = Play();
  _passes = 0;
  _turn = _place[leader] ? next(leader) : leader;
  _last.cleared = true;
}

void Daifugo::play(const Play& p) {
  _last = Event();
  if (over() || _giving) return;
  const int me = _turn;
  if (!p.cards) {
    if (!_field.cards) return;
    ++_passes;
    // 最後に出した人のほかが全員パスしたら、場を流す
    int others = 0;
    for (int i = 0; i < kPlayers; ++i) others += !_place[i] && i != _fieldBy;
    if (_passes >= others) clear(_fieldBy);
    else _turn = next(me);
    return;
  }
  _hand[me] &= ~p.cards;
  _seen |= p.cards;
  _field = p;
  _fieldBy = me;
  _passes = 0;
  if (p.size >= 4) {
    _revolution = !_revolution;
    _last.revolution = true;
  }
  if (!_hand[me]) {
    _place[me] = ++_finished;
    _last.finished = me;
    if (_finished == kPlayers - 1) {
      for (int& q : _place)
        if (!q) q = ++_finished;
      return;
    }
  }
  if (!p.run && p.power == kEight) {
    _last.eight = true;
    clear(me);
  } else {
    _turn = next(me);
  }
}

Daifugo::Play Daifugo::quick(Random random) const {
  Play plays[kMaxPlays];
  const Set hand = _hand[_turn];
  const int n = list(hand, plays);
  if (!n) return Play();
  const int left = count(hand);
  int best = -1, bestScore = -100000;
  for (int i = 0; i < n; ++i) {
    const Play& p = plays[i];
    if (p.size == left) return p;
    // 弱い札を多く出し、強い札とジョーカーは残す。組を崩すのは避ける
    const int power = p.power == 13 ? 16 : _revolution ? 12 - p.power : p.power;
    int score = p.size * 10 - power * (left > 5 ? 4 : 2);
    if (p.cards >> kJoker & 1) score -= 25;
    if (!p.run) {
      if (p.power < 13 && count(hand & sameRank(p.power)) > p.size) score -= 10;
      if (p.power == kEight) score += _field.cards ? 14 : -6;
    } else {
      score += 6;
    }
    score += below(8, random);
    if (score > bestScore) best = i, bestScore = score;
  }
  // 強い札しか出せないときは、序盤なら見送る
  if (_field.cards && bestScore < (left > 5 ? -42 : -60)) return Play();
  return plays[best];
}

Daifugo::Play Daifugo::think(Random random, int samples) const {
  Play plays[kMaxPlays];
  const int me = _turn;
  int n = list(_hand[me], plays);
  if (!n) return Play();
  for (int i = 0; i < n; ++i)
    if (plays[i].cards == _hand[me]) return plays[i];
  if (_field.cards) {
    if (n == kMaxPlays) --n;
    plays[n++] = Play();
  }
  if (n == 1) return plays[0];
  int32_t total[kMaxPlays] = {};
  const Set unseen = (kDeck | only(kJoker)) & ~_seen & ~_hand[me];
  for (int k = 0; k < samples; ++k) {
    Daifugo world = *this;
    // 見えていない札を、枚数だけ合わせて想像で配り直す
    Set rest = unseen;
    for (int i = 0; i < kPlayers; ++i) {
      if (i == me) continue;
      const int size = count(_hand[i]);
      world._hand[i] = 0;
      for (int c = 0; c < size; ++c) {
        const int x = pick(rest, random);
        world._hand[i] |= only(x);
        rest &= ~only(x);
      }
    }
    for (int i = 0; i < n; ++i) {
      Daifugo w = world;
      w.play(plays[i]);
      while (!w._place[me] && !w.over()) w.play(w.quick(random));
      total[i] += 5 - w._place[me];
      total[i] += w._place[me] == 1;  // 大富豪には少し重みを付ける
    }
  }
  int best = 0;
  for (int i = 1; i < n; ++i)
    if (total[i] > total[best]) best = i;
  return plays[best];
}
