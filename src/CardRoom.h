#pragma once
#include <M5Unified.h>

// コインを増やすカードゲームの部屋。一覧、遊んでいる画面、結果をまとめて受け持つ。Wi-Fiは使わない。
namespace cardroom {

void enter();
// x, y は触れ始めた場所(なければ -1)。最初の画面へ戻るなら false。save が false なら、コインを保存しない
bool update(int x, int y, bool home, bool save);
void draw(M5Canvas& c);
void demo();  // 開発用。人の番なら、Core2と同じ考え方で1手進める

}  // namespace cardroom
