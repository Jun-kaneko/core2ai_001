#include "Purse.h"

#include <Preferences.h>

namespace purse {

static Preferences prefs;
static int count = kFirst;

void begin() {
  prefs.begin("advcoins", false);
  reload();
}

int coins() { return count; }

void reload() { count = prefs.getInt("coins", kFirst); }

void set(int n) {
  if (n < 0) prefs.remove("coins");
  else prefs.putInt("coins", n);
  reload();
}

void add(int n, bool save) {
  count = constrain(count + n, 0, kMax);
  if (save) prefs.putInt("coins", count);
}

}  // namespace purse
