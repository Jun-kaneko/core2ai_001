#include "Art.h"

#include <math.h>

namespace art {

uint32_t sky(int world) {
  static const uint32_t k[] = {0x002455u, 0x244992u, 0x240055u, 0x492400u, 0x000024u, 0x242424u};
  return k[world % 6];
}

uint32_t tint(int world) {
  static const uint32_t k[] = {0x49DBFFu, 0xDBFFFFu, 0xFF9255u, 0xFFDB55u, 0xB692FFu, 0xFFDBAAu};
  return k[world % 6];
}

void icon(M5Canvas& c, int world, int x, int y) {
  const uint32_t t = tint(world);
  switch (world) {
    case 0:  // クラゲ
      c.fillArc(x, y, 0, 15, 180, 360, t);
      for (int i = -2; i <= 2; ++i)
        for (int k = 0; k < 14; ++k) c.fillRect(x + i * 6 + (int)(2 * sinf(k * 0.6f + i)) - 1, y + 2 + k, 2, 1, t);
      c.fillCircle(x - 5, y - 6, 2, sky(0));
      c.fillCircle(x + 5, y - 6, 2, sky(0));
      break;
    case 1:  // 浮かぶ島
      c.fillTriangle(x - 18, y + 2, x + 18, y + 2, x, y + 18, 0x926D24u);
      c.fillEllipse(x, y + 1, 18, 4, 0x49B655u);
      c.fillRect(x - 2, y - 10, 4, 11, 0x926D24u);
      c.fillCircle(x, y - 12, 7, 0x49DB55u);
      c.fillEllipse(x + 15, y + 14, 8, 3, t);
      break;
    case 2:  // ちょうちん
      c.fillRect(x - 6, y - 17, 12, 4, 0x926D24u);
      c.fillEllipse(x, y, 13, 14, 0xFF4900u);
      for (int i = -1; i <= 1; ++i) c.drawFastHLine(x - 12, y + i * 7, 25, 0x922400u);
      c.fillRect(x - 6, y + 13, 12, 4, 0x926D24u);
      c.fillCircle(x - 5, y - 2, 3, 0xFFFFAAu);
      c.fillCircle(x + 5, y - 2, 3, 0xFFFFAAu);
      break;
    case 3:  // ピラミッドと日
      c.fillCircle(x + 11, y - 10, 6, 0xFF9200u);
      c.fillTriangle(x - 19, y + 15, x + 13, y + 15, x - 3, y - 12, t);
      c.fillTriangle(x + 13, y + 15, x + 19, y + 15, x - 3, y - 12, 0xB69200u);
      break;
    case 4:  // 輪のある星
      c.fillCircle(x, y, 11, t);
      c.drawEllipse(x, y, 19, 5, 0xFFFFFFu);
      c.drawEllipse(x, y, 18, 4, 0xFFFFFFu);
      c.fillRect(x - 10, y - 5, 21, 4, t);
      c.fillCircle(x - 15, y - 14, 1, 0xFFFFFFu);
      c.fillCircle(x + 16, y - 11, 1, 0xFFFFFFu);
      c.fillCircle(x + 12, y + 15, 1, 0xFFFFFFu);
      break;
    default:  // 博物館
      c.fillTriangle(x - 18, y - 5, x + 18, y - 5, x, y - 17, t);
      for (int i = 0; i < 4; ++i) c.fillRect(x - 15 + i * 9, y - 3, 4, 14, t);
      c.fillRect(x - 18, y + 12, 36, 4, t);
      break;
  }
}

void die(M5Canvas& c, int cx, int cy, int size, int face, uint32_t color, float angle) {
  const float h = size / 2.0f, s = sinf(angle), k = cosf(angle);
  const auto px = [&](float x, float y) { return (int)lroundf(cx + x * k - y * s); };
  const auto py = [&](float x, float y) { return (int)lroundf(cy + x * s + y * k); };
  if (angle == 0) {
    c.fillRoundRect(cx - h, cy - h, size, size, size / 6, color);
  } else {
    c.fillTriangle(px(-h, -h), py(-h, -h), px(h, -h), py(h, -h), px(h, h), py(h, h), color);
    c.fillTriangle(px(-h, -h), py(-h, -h), px(h, h), py(h, h), px(-h, h), py(-h, h), color);
  }
  const float d = size * 0.27f;
  const int r = size / (face == 1 ? 7 : 11) + 1;
  const auto pip = [&](float x, float y) { c.fillCircle(px(x, y), py(x, y), r, face == 1 ? 0xDB0000u : 0x101828u); };
  if (face % 2) pip(0, 0);
  if (face >= 2) pip(-d, -d), pip(d, d);
  if (face >= 4) pip(d, -d), pip(-d, d);
  if (face == 6) pip(-d, 0), pip(d, 0);
}

void coin(M5Canvas& c, int x, int y, int r) {
  c.fillCircle(x, y, r, 0xB69200u);
  c.fillCircle(x, y, r - 1, 0xFFDB00u);
  c.fillRect(x - 1, y - r / 2, 3, r + 1, 0xB69200u);
}

void book(M5Canvas& c, int x, int y, uint32_t now, uint32_t color) {
  const int w = 52, h = 58;
  c.fillRoundRect(x - w - 4, y - h / 2 - 1, w * 2 + 8, h + 8, 5, 0x6D4924u);
  c.fillRect(x - w, y - h / 2, w * 2, h, 0xFFFFDBu);
  c.drawFastVLine(x, y - h / 2, h, 0xB6B6AAu);
  // 右のページに、文字が1行ずつ書かれていく
  const uint32_t t = now % 2400;
  for (int i = 0; i < 5; ++i) {
    c.fillRect(x - w + 7, y - 20 + i * 10, 38, 2, 0xB6B6AAu);
    const int len = (int)t / 8 - i * 42;
    if (t < 1750 && len > 0) c.fillRect(x + 7, y - 20 + i * 10, len < 38 ? len : 38, 2, 0x494955u);
  }
  if (t < 1750) {  // 羽ペン
    const int row = min<int>(4, t / 8 / 42), col = min<int>(38, (int)t / 8 - row * 42);
    const int px = x + 7 + col, py = y - 19 + row * 10;
    c.fillTriangle(px, py, px + 9, py - 25, px + 19, py - 21, color);
    c.drawLine(px, py, px + 14, py - 23, 0x494955u);
  } else {  // めくれるページ
    const float a = (t - 1750) / 650.0f * (float)M_PI;
    const int ex = x + (int)(w * cosf(a)), lift = (int)(14 * sinf(a));
    c.fillTriangle(x, y - h / 2, ex, y - h / 2 - lift, ex, y + h / 2 - lift, 0xFFFFFFu);
    c.fillTriangle(x, y - h / 2, x, y + h / 2, ex, y + h / 2 - lift, 0xFFFFFFu);
    c.drawLine(ex, y - h / 2 - lift, ex, y + h / 2 - lift, 0xB6B6AAu);
  }
}

}  // namespace art
