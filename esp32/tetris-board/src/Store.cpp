#include "Store.h"
#include <Preferences.h>

namespace Store {
namespace {
constexpr char Name[] = "board";
}

uint32_t get(const char *key, uint32_t fallback) {
  Preferences store;
  // Opening read-only fails harmlessly before the first value is saved.
  if (!store.begin(Name, true))
    return fallback;
  const uint32_t value = store.getUInt(key, fallback);
  store.end();
  return value;
}

void put(const char *key, uint32_t value) {
  Preferences store;
  if (!store.begin(Name, false))
    return;
  store.putUInt(key, value);
  store.end();
}
}
