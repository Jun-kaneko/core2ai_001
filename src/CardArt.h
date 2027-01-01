#pragma once
#include <M5Unified.h>

#include "Cards.h"

namespace cardart {

constexpr uint32_t kTable = 0x004924u;
void suit(M5Canvas& c, int s, int cx, int cy, int size);  // size はおよその幅
// 左上に数字とマークを描く。重ねても読めるように、左の端だけで区別がつく
void face(M5Canvas& c, int card, int x, int y, int w, int h, bool dim = false);
// 手札用。数字とマークを大きく描く
enum class Look { Plain, Dim, Chosen };
void cell(M5Canvas& c, int card, int x, int y, int w, int h, Look look);
void back(M5Canvas& c, int x, int y, int w, int h);

}  // namespace cardart
