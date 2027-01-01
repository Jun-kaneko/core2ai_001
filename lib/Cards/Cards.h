#pragma once
#include <cstdint>

// トランプの共通部分。手札は64ビットの集合で持つ。番号 = 強さ(3が0、2が12)×4 + マーク。ジョーカーは52
namespace cards {

typedef uint64_t Set;
typedef uint32_t (*Random)();

enum Suit { Club, Diamond, Heart, Spade };
constexpr int kJoker = 52;

constexpr int make(int rank, int suit) { return (rank + 10) % 13 * 4 + suit; }  // rankは1(A)〜13(K)
constexpr int suitOf(int card) { return card % 4; }
constexpr int powerOf(int card) { return card / 4; }             // 3が0、Aが11、2が12、ジョーカーが13
constexpr int rankOf(int card) { return (card / 4 + 2) % 13 + 1; }
// 1枚だけの集合。bit という名前はArduinoのマクロと重なる
constexpr Set only(int card) { return (Set)1 << card; }
constexpr Set kDeck = ((Set)1 << 52) - 1;

inline int count(Set s) { return __builtin_popcountll(s); }
inline int lowest(Set s) { return __builtin_ctzll(s); }  // 空では使わない
int pick(Set s, Random random);                          // 1枚を等しい確率で選ぶ
uint32_t below(uint32_t n, Random random);

}  // namespace cards
