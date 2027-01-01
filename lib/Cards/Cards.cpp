#include "Cards.h"

namespace cards {

uint32_t below(uint32_t n, Random random) { return ((uint64_t)random() * n) >> 32; }

int pick(Set s, Random random) {
  for (int n = below(count(s), random); n > 0; --n) s &= s - 1;
  return lowest(s);
}

}  // namespace cards
