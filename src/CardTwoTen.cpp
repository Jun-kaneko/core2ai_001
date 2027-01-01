// ツーテンジャックの画面と進行。ルールは lib/Cards/TwoTenJack
#include <Preferences.h>

#include "CardArt.h"
#include "CardGame.h"
#include "Feedback.h"
#include "TwoTenJack.h"
#include "Ui.h"

namespace {

using namespace cards;
using feedback::Effect;

constexpr int kSamples = 24;
constexpr uint32_t kThinkMs = 700;   // 速すぎて見落とさないように
constexpr uint32_t kShowMs = 1500;   // 取った札を見せる時間。触れると先へ進む
constexpr int kW = 58, kH = 76, kHandY = 158;

class TwoTenGame : public CardGame {
 public:
  const char* title() const override { return "ツーテンジャック"; }
  const char* prize() const override { return "勝ち3枚 20点以上5枚 引分1枚"; }

  void start(bool) override {
    Preferences p;
    p.begin("advcards", false);
    const int n = p.getUChar("trump", 0);  // クラブ、ダイヤ、ハートの順に変わる
    p.putUChar("trump", (n + 1) % 3);
    p.end();
    _game.start(n % 3, below(2, esp_random), esp_random);
    _at = millis();
  }

  void update(int x, int y) override {
    const uint32_t t = millis() - _at;
    if (_game.over()) return;
    if (_game.trickDone()) {
      if (t < kShowMs && !(x >= 0 && t > 300)) return;
      _game.collect();
      _at = millis();
      return;
    }
    if (_game.turn() == 1) {
      if (t >= kThinkMs) put(_game.think(esp_random, kSamples));
      return;
    }
    int i = 0;
    for (Set s = _game.hand(0); s; s &= s - 1, ++i) {
      const ui::Rect r = {cardX(i), kHandY, kW, kH};
      if (r.has(x, y)) {
        if (_game.legal() & only(lowest(s))) put(lowest(s));
        else feedback::play(Effect::Error);
        return;
      }
    }
  }

  void demo() override {
    if (!_game.over() && !_game.trickDone() && _game.turn() == 0) put(_game.think(esp_random, 1));
    else if (_game.trickDone()) _at = millis() - kShowMs;
    else _at = millis() - kThinkMs;
  }

  void draw(M5Canvas& c) override {
    char buf[48];
    c.fillScreen(cardart::kTable);
    c.fillRect(0, 0, 320, 24, ui::kBg);
    ui::text(c, "切り札", 8, 12, 16, ui::kWhite, middle_left);
    c.fillRoundRect(60, 2, 22, 20, 4, ui::kWhite);
    cardart::suit(c, _game.trump(), 71, 12, 14);
    snprintf(buf, sizeof(buf), "山札 %d枚", _game.stock());
    ui::text(c, buf, 312, 12, 16, ui::kSub, middle_right);
    for (int i = 0; i < 2; ++i) {
      const int x = i ? 44 : 276;
      ui::text(c, i ? "Core2" : "あなた", x, 50, 16, ui::kWhite);
      snprintf(buf, sizeof(buf), "%d", _game.points(i));
      ui::text(c, buf, x, 76, 24, _game.points(i) < 0 ? ui::kBad : ui::kAccent);
      ui::text(c, "点", x, 100, 16, ui::kSub);
      const int card = _game.played(i);
      const int cx = i ? 98 : 164;
      if (card >= 0) drawCard(c, card, cx, 32, false);
      else c.drawRoundRect(cx, 32, kW, kH, 4, 0x249249u);
    }
    if (_game.trickDone()) {
      const int w = _game.trickWinner();
      const int v = TwoTenJack::value(_game.played(0), _game.trump()) + TwoTenJack::value(_game.played(1), _game.trump());
      snprintf(buf, sizeof(buf), "%sが取った %+d点", w ? "Core2" : "あなた", v);
      const bool good = w ? v < 0 : v > 0;
      ui::text(c, buf, 160, 134, 20, v == 0 ? ui::kWhite : good ? ui::kGood : ui::kBad);
    } else {
      ui::text(c, _game.turn() ? "Core2が考えています" : _game.played(1) < 0 ? "好きな札を出せます" : "同じマークがあれば出します", 160, 134, 16, ui::kWhite);
    }
    const bool mine = !_game.trickDone() && _game.turn() == 0;
    int i = 0;
    for (Set s = _game.hand(0); s; s &= s - 1, ++i)
      drawCard(c, lowest(s), cardX(i), kHandY, mine && !(_game.legal() & only(lowest(s))));
  }

  bool finished() const override { return _game.over(); }
  int coins() const override {
    const int p = _game.points(0);
    return p >= 20 ? 5 : p > 0 ? 3 : p == 0 ? 1 : 0;
  }
  const char* result() const override { return _game.points(0) > 0 ? "勝ち!" : _game.points(0) ? "負け" : "引き分け"; }
  const char* detail() const override {
    static char buf[48];
    snprintf(buf, sizeof(buf), "あなた %d点  Core2 %d点", _game.points(0), _game.points(1));
    return buf;
  }

 private:
  int cardX(int i) const { return 160 - (count(_game.hand(0)) * (kW + 10) - 10) / 2 + i * (kW + 10); }

  void put(int card) {
    _game.play(card);
    _at = millis();
    if (!_game.trickDone()) return feedback::play(Effect::Tap);
    const int v = TwoTenJack::value(_game.played(0), _game.trump()) + TwoTenJack::value(_game.played(1), _game.trump());
    const int mine = _game.trickWinner() ? -v : v;
    feedback::play(mine >= 5 ? Effect::Good : mine <= -5 ? Effect::Bad : Effect::Page);
  }

  // 札の下に点を出す。覚えなくても遊べるように
  void drawCard(M5Canvas& c, int card, int x, int y, bool dim) {
    cardart::face(c, card, x, y, kW, kH, dim);
    const int v = TwoTenJack::value(card, _game.trump());
    if (!v) return;
    char buf[8];
    snprintf(buf, sizeof(buf), "%+d", v);
    ui::text(c, buf, x + 5, y + kH - 11, 16, v > 0 ? 0x006D00u : 0xB60000u, middle_left);
  }

  TwoTenJack _game;
  uint32_t _at = 0;
};

}  // namespace

CardGame& twoTenJackGame() {
  static TwoTenGame g;
  return g;
}
