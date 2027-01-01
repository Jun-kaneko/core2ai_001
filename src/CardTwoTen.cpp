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
constexpr int kW = 58, kH = 76, kHandY = 160;

class TwoTenGame : public CardGame {
 public:
  explicit TwoTenGame(int players) : _players(players) {}
  const char* title() const override { return _players == 2 ? "ツーテンジャック 2人" : "ツーテンジャック 4人"; }
  const char* prize() const override { return "勝ち3枚 20点以上5枚 引分1枚"; }

  void start(bool) override {
    Preferences p;
    p.begin("advcards", false);
    const int n = p.getUChar("trump", 0);  // クラブ、ダイヤ、ハートの順に変わる
    p.putUChar("trump", (n + 1) % 3);
    p.end();
    _game.start(_players, n % 3, below(_players, esp_random), esp_random);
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
    if (_game.turn() != 0) {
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
    // 出す順に左から並べ、あなたを右端に置く
    const bool done = _game.trickDone();
    for (int k = 0; k < _players; ++k) {
      const int i = (k + 1) % _players;
      const int pitch = _players == 2 ? 120 : 79, x = 160 + (2 * k - _players + 1) * pitch / 2;
      if (!done && _game.turn() == i) c.fillRoundRect(x - 39, 26, 78, 20, 5, 0x6D4900u);
      snprintf(buf, sizeof(buf), "%s", name(i));
      const int w = strlen(name(i)) > 5 ? 48 : strlen(name(i)) * 8;
      const int left = x - (w + 32) / 2;
      ui::text(c, buf, left, 36, 16, ui::kWhite, middle_left);
      snprintf(buf, sizeof(buf), "%d", _game.points(i));
      ui::text(c, buf, left + w + 32, 36, 16, _game.points(i) < 0 ? ui::kBad : ui::kAccent, middle_right);
      const int card = _game.played(i), cx = x - kW / 2;
      if (card >= 0) drawCard(c, card, cx, 49, false);
      else c.drawRoundRect(cx, 49, kW, kH, 4, 0x249249u);
      if (done && _game.trickWinner() == i)
        for (int e = 1; e < 4; ++e) c.drawRoundRect(cx - e, 49 - e, kW + 2 * e, kH + 2 * e, 5, ui::kAccent);
    }
    if (done) {
      const int w = _game.trickWinner(), v = _game.trickValue();
      snprintf(buf, sizeof(buf), "%sが取った %+d点", name(w), v);
      const bool good = w && _players == 2 ? v < 0 : v > 0;
      ui::text(c, buf, 160, 143, 20, !v || (w && _players > 2) ? ui::kWhite : good ? ui::kGood : ui::kBad);
    } else if (_game.turn()) {
      snprintf(buf, sizeof(buf), "%sが考えています", name(_game.turn()));
      ui::text(c, buf, 160, 143, 16, ui::kWhite);
    } else {
      ui::text(c, _game.played(_game.leader()) < 0 ? "好きな札を出せます" : "最初の札と同じマークがあれば出します", 160, 143, 16, ui::kWhite);
    }
    const bool mine = !_game.trickDone() && _game.turn() == 0;
    int i = 0;
    for (Set s = _game.hand(0); s; s &= s - 1, ++i)
      drawCard(c, lowest(s), cardX(i), kHandY, mine && !(_game.legal() & only(lowest(s))));
  }

  bool finished() const override { return _game.over(); }
  int coins() const override {
    if (_game.place(0) > 1) return 0;
    return tied() ? 1 : _game.points(0) >= 20 ? 5 : 3;
  }
  const char* result() const override {
    static const char* const kPlaces[] = {"", "1位", "2位", "3位", "4位"};
    if (_game.place(0) == 1) return tied() ? "引き分け" : "勝ち!";
    return _players == 2 ? "負け" : kPlaces[_game.place(0)];
  }
  const char* detail() const override {
    static char buf[80];
    size_t n = 0;
    for (int i = 0; i < _players; ++i) n += snprintf(buf + n, sizeof(buf) - n, "%s%s %d点", i ? "  " : "", name(i), _game.points(i));
    return buf;
  }

 private:
  const char* name(int player) const {
    static const char* const kNames[] = {"あなた", "A", "B", "C"};
    return player && _players == 2 ? "Core2" : kNames[player];
  }
  bool tied() const {  // 同点の1位
    for (int i = 1; i < _players; ++i)
      if (_game.place(i) == 1) return true;
    return false;
  }
  int cardX(int i) const { return 160 - (count(_game.hand(0)) * (kW + 10) - 10) / 2 + i * (kW + 10); }

  void put(int card) {
    _game.play(card);
    _at = millis();
    if (!_game.trickDone()) return feedback::play(Effect::Tap);
    const int v = _game.trickValue();
    const int mine = _game.trickWinner() == 0 ? v : _players == 2 ? -v : 0;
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

  const int _players;
  TwoTenJack _game;
  uint32_t _at = 0;
};

}  // namespace

CardGame& twoTenJackGame(int players) {
  static TwoTenGame two(2), four(4);
  return players == 2 ? two : four;
}
