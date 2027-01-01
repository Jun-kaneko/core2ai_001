#include "CardArt.h"

#include "Ui.h"

namespace cardart {

void suit(M5Canvas& c, int s, int x, int y, int size) {
  const int r = size / 4 + (size > 12), h = size / 2;
  const uint32_t color = s == cards::Diamond || s == cards::Heart ? 0xDB0000u : 0x000000u;
  switch (s) {
    case cards::Club:
      c.fillCircle(x, y - r, r, color);
      c.fillCircle(x - r, y + r / 2, r, color);
      c.fillCircle(x + r, y + r / 2, r, color);
      c.fillTriangle(x, y, x - r, y + h, x + r, y + h, color);
      break;
    case cards::Diamond:
      c.fillTriangle(x - h + 1, y, x + h - 1, y, x, y - h, color);
      c.fillTriangle(x - h + 1, y, x + h - 1, y, x, y + h, color);
      break;
    case cards::Heart:
      c.fillCircle(x - r, y - r / 2, r, color);
      c.fillCircle(x + r, y - r / 2, r, color);
      c.fillTriangle(x - 2 * r, y, x + 2 * r, y, x, y + h, color);
      break;
    default:
      c.fillCircle(x - r, y + r / 2, r, color);
      c.fillCircle(x + r, y + r / 2, r, color);
      c.fillTriangle(x - 2 * r, y + r / 2 - 1, x + 2 * r, y + r / 2 - 1, x, y - h, color);
      c.fillTriangle(x, y, x - r, y + h, x + r, y + h, color);
      break;
  }
}

static const char* const kRanks[] = {"A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};

void cell(M5Canvas& c, int card, int x, int y, int w, int h, Look look) {
  c.fillRoundRect(x, y, w, h, 5, look == Look::Dim ? 0x6D6D55u : look == Look::Chosen ? 0xFFDB00u : 0xFFFFFFu);
  if (look == Look::Chosen)
    for (int i = 0; i < 3; ++i) c.drawRoundRect(x + i, y + i, w - 2 * i, h - 2 * i, 5, 0xFF6D00u);
  const int mid = y + h / 2;
  if (card == cards::kJoker) {
    ui::text(c, "JO", x + w / 2, mid - 10, 20, 0x6D00AAu);
    ui::text(c, "KER", x + w / 2, mid + 10, 20, 0x6D00AAu);
    return;
  }
  const int s = cards::suitOf(card);
  ui::text(c, kRanks[cards::rankOf(card) - 1], x + w / 2, mid - 10, 24, s == cards::Diamond || s == cards::Heart ? 0xDB0000u : 0x000000u);
  suit(c, s, x + w / 2, mid + 12, 16);
}

void face(M5Canvas& c, int card, int x, int y, int w, int h, bool dim) {
  c.fillRoundRect(x, y, w, h, 4, dim ? 0x92926Du : 0xFFFFFFu);
  c.drawRoundRect(x, y, w, h, 4, 0x494955u);
  if (card == cards::kJoker) {
    ui::text(c, "J", x + 10, y + 11, 16, 0x6D00AAu);
    ui::text(c, "K", x + 10, y + 27, 16, 0x6D00AAu);
    ui::text(c, "R", x + 10, y + 43, 16, 0x6D00AAu);
    if (w > 34) c.fillCircle(x + w - 12, y + h - 14, 7, 0x6D00AAu);
    return;
  }
  const int s = cards::suitOf(card);
  const uint32_t color = s == cards::Diamond || s == cards::Heart ? 0xDB0000u : 0x000000u;
  ui::text(c, kRanks[cards::rankOf(card) - 1], x + 10, y + 11, 16, color);
  suit(c, s, x + 10, y + 28, 12);
  if (w > 34) suit(c, s, x + w - 14, y + h - 16, w > 50 ? 20 : 14);
}

void back(M5Canvas& c, int x, int y, int w, int h) {
  c.fillRoundRect(x, y, w, h, 4, 0xFFFFFFu);
  c.fillRoundRect(x + 2, y + 2, w - 4, h - 4, 3, 0x244992u);
  for (int i = 6; i < h - 4; i += 8)
    for (int k = 6; k < w - 4; k += 8) c.fillRect(x + k, y + i, 2, 2, 0x92B6FFu);
}

}  // namespace cardart
