#pragma once
#include <M5Unified.h>

#include <string>

// 画面の共通部品。色は 0xRRGGBBu(u を付けないと16ビット色と解釈される)。
namespace ui {

constexpr uint32_t kBg = 0x101828u;
constexpr uint32_t kPanel = 0x24406Bu;
constexpr uint32_t kWhite = 0xFFFFFFu;
constexpr uint32_t kSub = 0xB6B6AAu;
constexpr uint32_t kDim = 0x494955u;
constexpr uint32_t kAccent = 0xFFDB00u;
constexpr uint32_t kGood = 0x49DB55u;
constexpr uint32_t kBad = 0xFF6D55u;

struct Rect {
  int x, y, w, h;
  bool has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

inline const lgfx::IFont* font(int size) {
  return size >= 24 ? &fonts::lgfxJapanGothic_24 : size >= 20 ? &fonts::lgfxJapanGothic_20 : &fonts::lgfxJapanGothic_16;
}

inline void text(M5Canvas& c, const std::string& s, int x, int y, int size, uint32_t color,
                 textdatum_t datum = middle_center) {
  c.setFont(font(size));
  c.setTextColor(color);
  c.setTextDatum(datum);
  c.drawString(s.c_str(), x, y);
}

inline void button(M5Canvas& c, const Rect& r, const char* label, int size, uint32_t fill = kPanel, uint32_t color = kWhite) {
  c.fillRoundRect(r.x, r.y, r.w, r.h, 8, fill);
  text(c, label, r.x + r.w / 2, r.y + r.h / 2, size, color);
}

}  // namespace ui
