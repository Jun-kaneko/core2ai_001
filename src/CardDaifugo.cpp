// 大富豪の画面と進行。ルールは lib/Cards/Daifugo
#include "CardArt.h"
#include "CardGame.h"
#include "Daifugo.h"
#include "Feedback.h"
#include "Ui.h"

namespace {

using namespace cards;
using feedback::Effect;

constexpr int kSamples = 10;
constexpr uint32_t kThinkMs = 800;
constexpr uint32_t kClearMs = 1000;  // 場が流れる前に、出た札を見せる時間
constexpr int kW = 40, kH = 62;
constexpr ui::Rect kPass = {4, 98, 86, 36};
constexpr ui::Rect kPut = {230, 98, 86, 36};
constexpr const char* kNames[] = {"あなた", "A", "B", "C"};
constexpr const char* kPlaces[] = {"", "大富豪", "富豪", "貧民", "大貧民"};

class DaifugoGame : public CardGame {
 public:
  const char* title() const override { return "大富豪"; }
  const char* prize() const override { return "大富豪5枚 富豪3枚 貧民1枚"; }

  void start(bool again) override {
    if (again) _game.dealAgain(esp_random);
    else _game.deal(esp_random);
    _exchange = again;
    _chosen = 0;
    _shown = Daifugo::Play();
    _shownBy = -1;
    _note = "";
    for (bool& p : _passed) p = false;
    _at = millis();
    refresh();
  }

  void update(int x, int y) override {
    if (finished()) return;
    if (x >= 0) tapHand(x, y);
    if (_exchange) {
      if (!kPut.has(x, y)) return;
      if (_game.giving() && !_game.give(_chosen)) return feedback::play(Effect::Error);
      feedback::play(Effect::Start);
      _exchange = false;
      _chosen = 0;
      _at = millis();
      refresh();
      return;
    }
    const uint32_t t = millis() - _at;
    if (_clearing) {
      if (t < kClearMs) return;
      _clearing = false;
      refresh();
      _shown = Daifugo::Play();
      _shownBy = -1;
      _note = "";
      for (bool& p : _passed) p = false;
      _at = millis();
      return;
    }
    if (_game.turn() != 0) {
      if (t >= kThinkMs) put(_game.think(esp_random, kSamples));
      return;
    }
    if (kPass.has(x, y)) {
      if (!_game.field().cards) return feedback::play(Effect::Error);
      _chosen = 0;
      put(Daifugo::Play());
    } else if (kPut.has(x, y)) {
      Daifugo::Play p;
      if (!_game.fits(_chosen, p)) return feedback::play(Effect::Error);
      put(p);
    }
  }

  void demo() override {
    if (finished()) return;
    if (_exchange) {
      _chosen = 0;
      for (Set h = _game.hand(0); count(_chosen) < _game.giving(); h &= h - 1) _chosen |= h & -h;
      update(kPut.x + 1, kPut.y + 1);
    } else if (_clearing) {
      _at = millis() - kClearMs;
    } else if (_game.turn() == 0) {
      put(_game.think(esp_random, 1));
    } else {
      _at = millis() - kThinkMs;
    }
  }

  void draw(M5Canvas& c) override {
    char buf[48];
    c.fillScreen(_game.revolution() ? 0x490024u : cardart::kTable);
    for (int i = 1; i < 4; ++i) {
      const int x = 4 + (i - 1) * 105;
      const bool now = !_exchange && !_clearing && _game.turn() == i && !finished();
      c.fillRoundRect(x, 2, 102, 26, 6, now ? 0x6D4900u : ui::kBg);
      ui::text(c, kNames[i], x + 12, 15, 20, ui::kWhite);
      if (_game.place(i)) {
        ui::text(c, kPlaces[_game.place(i)], x + 60, 15, 16, ui::kAccent);
      } else {
        snprintf(buf, sizeof(buf), "%d枚", count(_game.hand(i)));
        ui::text(c, buf, x + 42, 15, 16, ui::kWhite);
        if (_passed[i]) ui::text(c, "パス", x + 80, 15, 16, ui::kSub);
      }
    }
    const char* status = "";
    if (_exchange) {
      drawRow(c, _game.received());
      ui::text(c, "もらった札", 52, 62, 16, ui::kWhite);
      snprintf(buf, sizeof(buf), "渡す札を%d枚", _game.giving());
      status = _game.giving() ? buf : "交換しました";
      const bool ok = count(_chosen) == _game.giving();
      ui::button(c, kPut, _game.giving() ? "渡す" : "始める", 24, ok ? 0x246D49u : 0x242424u, ok ? ui::kWhite : 0x6D6D55u);
    } else {
      if (_shown.cards) {
        drawRow(c, _shown.cards);
        ui::text(c, kNames[_shownBy], 6, 40, 16, ui::kSub, middle_left);
      }
      if (_game.revolution()) ui::text(c, "革命中", 316, 40, 16, ui::kBad, middle_right);
      const bool field = _game.field().cards != 0;
      if (myTurn()) {
        Daifugo::Play p;
        const bool ok = _game.fits(_chosen, p);
        ui::button(c, kPass, "パス", 24, !field ? 0x242424u : _usable ? ui::kPanel : 0x6D4900u, field ? ui::kWhite : 0x6D6D55u);
        ui::button(c, kPut, "出す", 24, ok ? 0x246D49u : 0x242424u, ok ? ui::kWhite : 0x6D6D55u);
        status = !_usable ? "出せる札なし" : field ? "あなたの番" : "好きに出せます";
      } else if (!_clearing) {
        snprintf(buf, sizeof(buf), "%sの番", kNames[_game.turn()]);
        status = buf;
      }
      if (*_note) status = _note;
    }
    ui::text(c, status, 160, 116, 16, ui::kAccent);
    int i = 0;
    for (Set s = _game.hand(0); s; s &= s - 1, ++i) {
      const ui::Rect r = place(i);
      const Set me = s & -s;
      cardart::cell(c, lowest(s), r.x, r.y, r.w, r.h,
                    _chosen & me ? cardart::Look::Chosen : myTurn() && !(_usable & me) ? cardart::Look::Dim : cardart::Look::Plain);
    }
  }

  bool finished() const override { return _game.over() && !_clearing; }
  int coins() const override {
    static const int k[] = {0, 5, 3, 1, 0};
    return k[_game.place(0)];
  }
  const char* result() const override { return kPlaces[_game.place(0)]; }
  const char* detail() const override {
    static char buf[64];
    size_t n = 0;
    for (int p = 1; p <= 4; ++p)
      for (int i = 0; i < 4; ++i)
        if (_game.place(i) == p) n += snprintf(buf + n, sizeof(buf) - n, "%s%s", p > 1 ? " → " : "", kNames[i]);
    return buf;
  }

 private:
  bool myTurn() const { return !_exchange && !_clearing && !_game.over() && _game.turn() == 0; }
  void refresh() { _usable = myTurn() ? _game.usable() : 0; }

  void drawRow(M5Canvas& c, Set s) {
    const int n = count(s), d = n <= 1 ? 0 : min(kW + 4, (210 - kW) / (n - 1));
    int x = 160 - (d * (n - 1) + kW) / 2;
    for (; s; s &= s - 1, x += d) cardart::face(c, lowest(s), x, 32, kW, kH);
  }

  // 手札の i 番目の場所。指で選びやすいように、8枚以上なら2段に分けて重ねない
  ui::Rect place(int i) const {
    const int n = count(_game.hand(0));
    if (n <= 7) return {160 - n * 45 / 2 + i * 45, 158, 43, 66};
    const int cols = max(7, (n + 1) / 2), pitch = 316 / cols;
    return {2 + i % cols * pitch, 138 + i / cols * 51, pitch - 2, 49};
  }

  void tapHand(int x, int y) {
    int i = 0;
    for (Set s = _game.hand(0); s; s &= s - 1, ++i) {
      ui::Rect r = place(i);
      r.w += 2;  // すき間に触れても選べるように
      r.h += 2;
      if (r.has(x, y)) return choose(s & -s);
    }
  }

  void choose(Set card) {
    if (_chosen & card) {
      _chosen &= ~card;
    } else if (_exchange) {
      if (!_game.giving()) return;
      if (count(_chosen) >= _game.giving()) _chosen &= _chosen - 1;
      _chosen |= card;
    } else if (!myTurn()) {
      _chosen |= card;  // 待っている間に選んでおける
    } else if (!(_usable & card)) {
      return feedback::play(Effect::Error);
    } else if (_chosen && _game.partOfPlay(_chosen | card)) {
      _chosen |= card;
    } else {
      _chosen = _game.suggest(lowest(card));  // 前に選んだ札とは出せないので、選び直す
    }
    feedback::play(Effect::Tap);
  }

  void put(const Daifugo::Play& p) {
    const int me = _game.turn();
    _game.play(p);
    const auto& e = _game.last();
    _at = millis();
    _note = "";
    _chosen &= _game.hand(0);
    refresh();
    if (p.cards) {
      _shown = p;
      _shownBy = me;
      for (bool& b : _passed) b = false;
    } else {
      _passed[me] = true;
    }
    if (e.revolution) _note = _game.revolution() ? "革命!" : "革命返し!";
    else if (e.eight) _note = "8切り!";
    else if (e.cleared) _note = "流れた";
    if (e.finished == 0) {
      // 人の順位が決まったら、残りは見せずに終わらせる
      while (!_game.over()) _game.play(_game.think(esp_random, 1));
      _clearing = true;
      return;
    }
    _clearing = e.cleared || _game.over();
    refresh();
    feedback::play(e.revolution ? Effect::Good : e.eight ? Effect::Page : p.cards ? Effect::Tap : Effect::Rattle);
  }

  Daifugo _game;
  Daifugo::Play _shown;  // 場に見せている札。流れたあとも少し残す
  int _shownBy = -1;
  Set _chosen = 0, _usable = 0;
  bool _passed[4] = {};
  bool _exchange = false, _clearing = false;
  const char* _note = "";
  uint32_t _at = 0;
};

}  // namespace

CardGame& daifugoGame() {
  static DaifugoGame g;
  return g;
}
