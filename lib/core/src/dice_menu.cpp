#include "dice_menu.h"

namespace mt {
namespace {
struct Genre { const char* name; uint8_t first, size; };
struct MenuEntry { Style id; const char* name; };
struct LegacySelection { uint8_t genre, style; Style id; };
#include "dice_menu_data.inc"

const MenuEntry* entry(int genre, int style) {
  return style >= 0 && style < diceStyleCount(genre) ? &kMenu[kGenres[genre].first + style] : nullptr;
}
}

int diceGenreCount() { return sizeof(kGenres) / sizeof(kGenres[0]); }
const char* diceGenreName(int genre) {
  return genre >= 0 && genre < diceGenreCount() ? kGenres[genre].name : nullptr;
}
int diceStyleCount(int genre) {
  return genre >= 0 && genre < diceGenreCount() ? kGenres[genre].size : 0;
}
const char* diceStyleName(int genre, int style) {
  const auto* selected = entry(genre, style);
  return selected ? selected->name : nullptr;
}
Style diceStyleKey(int genre, int style) {
  const auto* selected = entry(genre, style);
  return selected ? selected->id : Style::Invalid;
}
DiceSelection diceSelection(Style key) {
  for (int genre = 0; genre < diceGenreCount(); ++genre)
    for (int style = 0; style < diceStyleCount(genre); ++style)
      if (diceStyleKey(genre, style) == key)
        return {static_cast<uint8_t>(genre), static_cast<uint8_t>(style)};
  return {0, 0};
}
Style diceLegacyStyleKey(int genre, int style) {
  for (const auto& previous : kLegacySelections)
    if (previous.genre == genre && previous.style == style) return previous.id;
  return Style::Invalid;
}
}
