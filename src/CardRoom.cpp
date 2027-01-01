#include "CardRoom.h"

#include "Art.h"
#include "CardArt.h"
#include "CardGame.h"
#include "Feedback.h"
#include "Purse.h"
#include "Ui.h"

namespace cardroom {
namespace {

using feedback::Effect;
using ui::Rect;

CardGame* const games[] = {&twoTenJackGame(4), &twoTenJackGame(2), &daifugoGame()};
constexpr int kGames = sizeof(games) / sizeof(games[0]);

enum class At { Menu, Playing, Result };
At at = At::Menu;
CardGame* game = nullptr;
bool asking = false;
int won = 0;
uint32_t since = 0;

constexpr uint32_t kGuardMs = 600;  // 連打したまま結果のボタンを押さないように
constexpr Rect kBack = {226, 4, 88, 32};
constexpr Rect kLeft = {12, 186, 144, 46};
constexpr Rect kRight = {164, 186, 144, 46};
constexpr Rect kAskLeft = {24, 140, 132, 46};
constexpr Rect kAskRight = {164, 140, 132, 46};
Rect row(int i) { return {8, 42 + i * 57, 304, 53}; }

void go(At a) {
  at = a;
  since = millis();
}

void start(CardGame* g, bool again) {
  game = g;
  asking = false;
  feedback::play(Effect::Start);
  game->start(again);
  go(At::Playing);
}

void drawPurse(M5Canvas& c, int x, int y) {
  char buf[16];
  art::coin(c, x, y, 9);
  snprintf(buf, sizeof(buf), "%d枚", purse::coins());
  ui::text(c, buf, x + 14, y + 1, 20, ui::kAccent, middle_left);
}

}  // namespace

void enter() {
  purse::reload();
  asking = false;
  go(At::Menu);
}

void demo() {
  if (at == At::Playing) game->demo();
}

bool update(int x, int y, bool home, bool save) {
  if (at == At::Menu) {
    if (home || kBack.has(x, y)) {
      feedback::play(Effect::Tap);
      return false;
    }
    for (int i = 0; i < kGames; ++i)
      if (row(i).has(x, y)) start(games[i], false);
    return true;
  }
  if (at == At::Playing) {
    if (asking) {
      if (home || kAskLeft.has(x, y)) asking = false;
      else if (kAskRight.has(x, y)) go(At::Menu);
      else return true;
      feedback::play(Effect::Tap);
      return true;
    }
    if (home) {
      asking = true;
      feedback::play(Effect::Tap);
      return true;
    }
    game->update(x, y);
    if (game->finished()) {
      won = game->coins();
      if (won) purse::add(won, save);
      feedback::play(won >= 3 ? Effect::End : won ? Effect::Good : Effect::Bad);
      go(At::Result);
    }
    return true;
  }
  if (millis() - since < kGuardMs) return true;
  if (kLeft.has(x, y)) {
    start(game, true);
  } else if (home || kRight.has(x, y)) {
    feedback::play(Effect::Tap);
    go(At::Menu);
  }
  return true;
}

void draw(M5Canvas& c) {
  if (at == At::Playing) {
    game->draw(c);
    if (asking) {
      c.fillRoundRect(12, 70, 296, 130, 10, ui::kBg);
      c.drawRoundRect(12, 70, 296, 130, 10, ui::kSub);
      ui::text(c, "このゲームをやめますか?", 160, 106, 20, ui::kWhite);
      ui::button(c, kAskLeft, "続ける", 24, 0x246D49u);
      ui::button(c, kAskRight, "やめる", 24);
    }
    return;
  }
  c.fillScreen(ui::kBg);
  char buf[40];
  if (at == At::Menu) {
    drawPurse(c, 20, 20);
    ui::text(c, "カードで増やす", 92, 21, 16, ui::kWhite, middle_left);
    ui::button(c, kBack, "冒険へ", 20);
    for (int i = 0; i < kGames; ++i) {
      const Rect r = row(i);
      c.fillRoundRect(r.x, r.y, r.w, r.h, 8, cardart::kTable);
      ui::text(c, games[i]->title(), r.x + 12, r.y + 17, 24, ui::kWhite, middle_left);
      ui::text(c, games[i]->prize(), r.x + 12, r.y + 40, 16, ui::kAccent, middle_left);
    }
    ui::text(c, "負けてもコインは減りません", 160, 225, 16, ui::kSub);
    return;
  }
  ui::text(c, game->title(), 160, 20, 20, ui::kSub);
  c.setFont(&fonts::lgfxJapanGothic_40);
  c.setTextColor(ui::kWhite);
  c.setTextDatum(middle_center);
  c.drawString(game->result(), 160, 62);
  ui::text(c, game->detail(), 160, 102, 16, ui::kWhite);
  art::coin(c, 104, 140, 12);
  snprintf(buf, sizeof(buf), "+%d枚", won);
  ui::text(c, buf, 122, 141, 24, ui::kAccent, middle_left);
  snprintf(buf, sizeof(buf), "(合計%d枚)", purse::coins());
  ui::text(c, buf, 196, 141, 16, ui::kSub, middle_left);
  ui::button(c, kLeft, "もう一度", 24, 0x246D49u);
  ui::button(c, kRight, "一覧へ", 24);
}

}  // namespace cardroom
