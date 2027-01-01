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
constexpr int kW = 40, kH = 62, kHandY = 174, kRaise = 12;
constexpr ui::Rect kPass = {6, 126, 84, 32};
constexpr ui::Rect kPut = {230, 126, 84, 32};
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
      return;
    }
    const uint32_t t = millis() - _at;
    if (_clearing) {
      if (t < kClearMs) return;
      _clearing = false;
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
      _chosen = 0;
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
      c.fillRoundRect(x, 3, 102, 40, 6, now ? 0x6D4900u : ui::kBg);
      ui::text(c, kNames[i], x + 14, 23, 20, ui::kWhite);
      if (_game.place(i)) {
        ui::text(c, kPlaces[_game.place(i)], x + 62, 23, 16, ui::kAccent);
      } else {
        snprintf(buf, sizeof(buf), "%d枚", count(_game.hand(i)));
        ui::text(c, buf, x + 62, _passed[i] ? 14 : 23, 16, ui::kWhite);
        if (_passed[i]) ui::text(c, "パス", x + 62, 32, 16, ui::kSub);
      }
    }
    if (_exchange) {
      drawRow(c, _game.received(), 0, 160, 56, 0);
      ui::text(c, "もらった札", 60, 86, 16, ui::kWhite);
      snprintf(buf, sizeof(buf), "渡す札を%d枚", _game.giving());
      ui::text(c, _game.giving() ? buf : "交換しました", 160, 142, 16, ui::kAccent);
      ui::button(c, kPut, _game.giving() ? "渡す" : "始める", 20, 0x246D49u);
    } else {
      if (_shown.cards) {
        drawRow(c, _shown.cards, 0, 160, 54, 0);
        snprintf(buf, sizeof(buf), "%s", kNames[_shownBy]);
        ui::text(c, buf, 6, 62, 16, ui::kSub, middle_left);
      }
      if (*_note) ui::text(c, _note, 314, 62, 16, ui::kAccent, middle_right);
      if (_game.revolution()) ui::text(c, "革命中", 314, 84, 16, ui::kBad, middle_right);
      const bool mine = _game.turn() == 0 && !_clearing;
      if (mine) {
        Daifugo::Play p;
        const bool ok = _game.fits(_chosen, p);
        ui::button(c, kPass, "パス", 20, _game.field().cards ? ui::kPanel : 0x242424u, _game.field().cards ? ui::kWhite : 0x6D6D55u);
        ui::button(c, kPut, "出す", 20, ok ? 0x246D49u : 0x242424u, ok ? ui::kWhite : 0x6D6D55u);
        ui::text(c, _game.field().cards ? "あなたの番" : "好きに出せます", 160, 142, 16, ui::kAccent);
      } else {
        snprintf(buf, sizeof(buf), "%sの番", kNames[_game.turn()]);
        if (!_clearing) ui::text(c, buf, 160, 142, 16, ui::kWhite);
      }
    }
    drawRow(c, _game.hand(0), _chosen, 160, kHandY, kRaise);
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
  static int step(int n) { return n <= 1 ? 0 : min(kW + 4, (308 - kW) / (n - 1)); }

  void drawRow(M5Canvas& c, Set s, Set raised, int cx, int y, int raise) {
    const int n = count(s), d = step(n);
    int x = cx - (d * (n - 1) + kW) / 2;
    for (; s; s &= s - 1, x += d)
      cardart::face(c, lowest(s), x, raised & (s & -s) ? y - raise : y, kW, kH);
  }

  void tapHand(int x, int y) {
    if (y < kHandY - kRaise) return;
    const Set hand = _game.hand(0);
    const int n = count(hand), d = step(n);
    const int left = 160 - (d * (n - 1) + kW) / 2;
    if (!n || x < left || x >= left + d * (n - 1) + kW) return;
    int i = d ? min(n - 1, (x - left) / d) : 0;
    Set s = hand;
    while (i--) s &= s - 1;
    _chosen ^= s & -s;
    feedback::play(Effect::Tap);
  }

  void put(const Daifugo::Play& p) {
    const int me = _game.turn();
    _game.play(p);
    const auto& e = _game.last();
    _at = millis();
    _note = "";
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
    feedback::play(e.revolution ? Effect::Good : e.eight ? Effect::Page : p.cards ? Effect::Tap : Effect::Rattle);
  }

  Daifugo _game;
  Daifugo::Play _shown;  // 場に見せている札。流れたあとも少し残す
  int _shownBy = -1;
  Set _chosen = 0;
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
