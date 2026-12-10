#pragma once
#include <stdint.h>
namespace mt {
// UI explanations do not decide editability: dim rows may still be configured for later use.
inline const char* parameterHint(bool inactive, bool editable, const char* reason) {
  if (inactive) return reason && reason[0] ? reason : "INACTIVE WITH CURRENT SETTINGS";
  return editable ? nullptr : "READ ONLY";
}

// Step a 0..127 time parameter across any flat integer-millisecond plateau so each press changes
// both the displayed and effective DSP time without altering the stored raw-to-ms curve.
template <typename MsFn>
inline uint8_t stepTimeParam(uint8_t cur, int delta, MsFn msOf) {
  if (delta == 0) return cur;
  const int dir = delta > 0 ? 1 : -1;
  int next = static_cast<int>(cur) + delta;
  if (next < 0) next = 0;
  else if (next > 127) next = 127;
  const uint16_t curMs = msOf(cur);
  const int limit = dir > 0 ? 127 : 0;
  while (next != limit && msOf(static_cast<uint8_t>(next)) == curMs) next += dir;
  if (dir < 0) {
    const uint16_t targetMs = msOf(static_cast<uint8_t>(next));
    while (next > 0 && msOf(static_cast<uint8_t>(next - 1)) == targetMs) --next;
  }
  return static_cast<uint8_t>(next);
}
}
