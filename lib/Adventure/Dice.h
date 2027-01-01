#pragma once
#include <cstdint>

// 本体を振るとサイコロが転がり、止めると目が決まる。時刻と乱数は外から渡す。
class Dice {
 public:
  typedef uint32_t (*Random)();
  enum class Phase { Ready, Tumbling, Done };

  explicit Dice(Random random) : _random(random) {}
  void reset();
  // g は加速度の大きさ(静止で約1.0)。目が変わったら true
  bool update(float g, uint32_t now);
  void poke(uint32_t now);  // 振れないときに、触れて転がす
  Phase phase() const { return _phase; }
  int face() const { return _face; }

  static constexpr float kShakeG = 0.7f;       // 静止からのずれがこれを超えたら、振ったとみなす
  static constexpr int kShakes = 3;            // 1回の衝撃では転がさない
  static constexpr uint32_t kWindowMs = 800;   // この時間に kShakes 回
  static constexpr uint32_t kMinMs = 900;      // 転がる最短の時間
  static constexpr uint32_t kCalmMs = 400;     // 振りやめてから止まるまで
  static constexpr uint32_t kStepMs = 90;      // 転がる間に目を変える間隔

 private:
  int roll();
  void begin(uint32_t now);

  Random _random;
  Phase _phase = Phase::Ready;
  int _face = 1;
  int _count = 0;
  uint32_t _firstAt = 0, _startAt = 0, _shakeAt = 0, _stepAt = 0;
};
