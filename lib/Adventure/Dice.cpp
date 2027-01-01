#include "Dice.h"

void Dice::reset() {
  _phase = Phase::Ready;
  _count = 0;
}

int Dice::roll() {
  uint32_t r;
  do r = _random(); while (r >= 4294967292u);  // 6で割り切れない端を捨て、どの目も同じ確率にする
  return r % 6 + 1;
}

void Dice::begin(uint32_t now) {
  _phase = Phase::Tumbling;
  _startAt = _shakeAt = _stepAt = now;
  _face = roll();
}

void Dice::poke(uint32_t now) {
  if (_phase == Phase::Ready) begin(now);
}

bool Dice::update(float g, uint32_t now) {
  const bool shaking = g > 1 + kShakeG || g < 1 - kShakeG;
  if (_phase == Phase::Ready && shaking) {
    if (!_count || now - _firstAt > kWindowMs) {
      _count = 0;
      _firstAt = now;
    }
    if (++_count >= kShakes) {
      begin(now);
      return true;
    }
  } else if (_phase == Phase::Tumbling) {
    if (shaking) _shakeAt = now;
    if (now - _startAt >= kMinMs && now - _shakeAt >= kCalmMs) {
      _face = roll();
      _phase = Phase::Done;
      return true;
    }
    if (now - _stepAt >= kStepMs) {
      _stepAt = now;
      _face = _face % 6 + 1;
      return true;
    }
  }
  return false;
}
