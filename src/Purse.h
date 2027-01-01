#pragma once

// 持っているコイン。Core2の保存領域(NVS)に置くので、電源を切っても残る。
namespace purse {

constexpr int kFirst = 10;
constexpr int kMax = 999;

void begin();
int coins();
// 増減する。save が false なら、次に読み直すまでの間だけ変わる(開発用の操作で、持ち主のコインを減らさないため)
void add(int n, bool save);
void reload();
void set(int n);  // 開発用。負なら消して、最初の枚数に戻す

}  // namespace purse
