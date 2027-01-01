#pragma once
#include <M5Unified.h>

// 絵。画像ファイルは使わず、図形だけで描く。
namespace art {

uint32_t sky(int world);                                  // 舞台ごとの背景の色
uint32_t tint(int world);                                 // 舞台ごとの目立つ色
void icon(M5Canvas& c, int world, int cx, int cy);        // 約40×40
void die(M5Canvas& c, int cx, int cy, int size, int face, uint32_t color, float angle = 0);
void coin(M5Canvas& c, int cx, int cy, int r);
void book(M5Canvas& c, int cx, int cy, uint32_t now, uint32_t color);  // ページがめくれる本

}  // namespace art
