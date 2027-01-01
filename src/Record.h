#pragma once

// 舞台ごとの最高得点。Core2の保存領域(NVS)に置くので、電源を切っても残る。
namespace record {

void begin();
int best(const char* world);               // まだなければ -1
bool submit(const char* world, int score);  // 更新したら true
void set(const char* world, int score);    // 確認用。-1で消す

}  // namespace record
