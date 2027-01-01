#include "Record.h"

#include <Preferences.h>

namespace record {

static Preferences prefs;

void begin() { prefs.begin("advbest", false); }

int best(const char* world) { return prefs.getInt(world, -1); }

bool submit(const char* world, int score) {
  if (score <= best(world)) return false;
  set(world, score);
  return true;
}

void set(const char* world, int score) {
  if (score < 0) prefs.remove(world);
  else prefs.putInt(world, score);
}

}  // namespace record
