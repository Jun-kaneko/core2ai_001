#include "Feedback.h"

#include <M5Unified.h>

namespace feedback {
namespace {

struct Step {
  uint16_t freq;  // 0なら無音
  uint16_t ms;    // 0なら終わり
  bool vibrate;
};

constexpr Step kTap[] = {{1175, 40, true}, {0, 0, false}};
constexpr Step kRattle[] = {{440, 20, false}, {0, 0, false}};
constexpr Step kStart[] = {{784, 90, false}, {1047, 90, false}, {1568, 160, false}, {0, 0, false}};
constexpr Step kPage[] = {{1047, 60, true}, {1319, 90, false}, {0, 0, false}};
constexpr Step kGood[] = {{1319, 90, true}, {1568, 90, false}, {2093, 220, true}, {0, 0, false}};
constexpr Step kBad[] = {{220, 120, true}, {147, 260, true}, {0, 0, false}};
constexpr Step kError[] = {{330, 120, true}, {262, 180, false}, {0, 0, false}};
constexpr Step kEnd[] = {{1047, 130, true}, {1319, 130, false}, {1568, 130, false}, {2093, 380, false}, {0, 0, false}};
constexpr const Step* kEffects[] = {kTap, kRattle, kStart, kPage, kGood, kBad, kError, kEnd};

constexpr uint8_t kVolume[kSoundLevels] = {0, 60, 120, 220};
constexpr uint8_t kVibration[kVibLevels] = {0, 130, 255};

int soundLevel = 1;
int vibLevel = 1;
const Step* step = nullptr;
uint32_t stepStart = 0;
int motor = 0;

// 電源ICへの書き込みを減らすため、変わったときだけ送る
void setMotor(int level) {
  if (level == motor) return;
  motor = level;
  M5.Power.setVibration(level);
}

void enter(const Step* s) {
  step = s->ms ? s : nullptr;
  stepStart = millis();
  setMotor(step && step->vibrate ? kVibration[vibLevel] : 0);
  if (step && step->freq && soundLevel) M5.Speaker.tone(step->freq, step->ms);
}

}  // namespace

void setLevels(int sound, int vibration) {
  soundLevel = sound;
  vibLevel = vibration;
  M5.Speaker.setVolume(kVolume[sound]);
}

void play(Effect e) { enter(kEffects[(int)e]); }

void stop() {
  step = nullptr;
  M5.Speaker.stop();
  setMotor(0);
}

void update() {
  if (step && millis() - stepStart >= step->ms) enter(step + 1);
}

}  // namespace feedback
