#pragma once

// 音と振動。鳴らしている間も、ほかの処理を止めない。
namespace feedback {

constexpr int kSoundLevels = 4;  // なし、小、中、大
constexpr int kVibLevels = 3;    // なし、弱、強

enum class Effect { Tap, Rattle, Start, Page, Good, Bad, Error, End };

void setLevels(int sound, int vibration);
void play(Effect e);
void stop();
void update();  // loop() から毎回呼ぶ

}  // namespace feedback
