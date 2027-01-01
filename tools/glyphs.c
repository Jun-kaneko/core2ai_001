// lgfxJapanGothic の16、20、24ドットすべてにある文字を、UTF-8で書き出す。
// 使い方は tools/make_glyphs.sh。探し方は M5GFX の U8g2font::getGlyph と同じ。
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
extern const uint8_t lgfx_font_japan_gothic_16[], lgfx_font_japan_gothic_20[], lgfx_font_japan_gothic_24[];

static uint32_t be(const uint8_t* p) { return p[0] << 8 | p[1]; }

static bool has(const uint8_t* font, uint32_t code) {
  const uint8_t* p = font + 23;
  if (code <= 255) {
    for (; p[1]; p += p[1])
      if (p[0] == code) return true;
    return false;
  }
  p += be(font + 21);
  const uint8_t* lut = p;
  uint32_t e;
  do {
    p += be(lut);
    e = be(lut + 2);
    lut += 4;
  } while (e < code);
  for (; (e = be(p)); p += p[2])
    if (e == code) return true;
  return false;
}

int main(void) {
  for (uint32_t c = 0x21; c < 0xFFFF; ++c) {
    if (!has(lgfx_font_japan_gothic_16, c) || !has(lgfx_font_japan_gothic_20, c) || !has(lgfx_font_japan_gothic_24, c)) continue;
    if (c < 0x80) putchar(c);
    else if (c < 0x800) printf("%c%c", 0xC0 | c >> 6, 0x80 | (c & 63));
    else printf("%c%c%c", 0xE0 | c >> 12, 0x80 | (c >> 6 & 63), 0x80 | (c & 63));
  }
  putchar('\n');
}
