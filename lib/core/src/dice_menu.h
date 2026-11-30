// Generated from data/dice-menu.json by scripts/generate_dice_menu.py.
#pragma once
#include <stdint.h>

namespace mt {
enum class Style : uint16_t {
  Invalid = 0,
  Acid = 0x02e4,
  AcidHouse = 0xc0ca,
  AcidBreaks = 0xeb31,
  AcidTechno = 0x8a9a,
  WarehouseTechno = 0xe09a,
  HypnoticTechno = 0xa1bd,
  DetroitTechno = 0x3dc1,
  DubTechno = 0x1d8d,
  Hardgroove = 0x77ac,
  MinimalTechno = 0xd27c,
  RollingDnb = 0xe50d,
  LiquidDnb = 0x57da,
  Neurofunk = 0x23e8,
  Jungle = 0x9fd3,
  HalftimeDnb = 0x09fb,
  JumpUp = 0x16c0,
  ClassicTrance = 0x4a75,
  ProgressiveTrance = 0x03be,
  Uplifting = 0x2161,
  Goa = 0x3bb8,
  DarkPsy = 0x948d,
  FullOn = 0x22d8,
  Gabber = 0xdaa4,
  IndustrialHardcore = 0x99c9,
  HappyHardcore = 0xdfba,
  BreakbeatHardcore = 0xb923,
  Idm = 0x63b0,
  Braindance = 0xb524,
  ClicksCuts = 0x5284,
  PolyrhythmicIdm = 0x845d,
  SpaceAmbient = 0x7c3d,
  DarkAmbient = 0xb48e,
  GenerativeAmbient = 0xd927,
  BerlinSchool = 0xafc4,
  ElectroIndustrial = 0x353a,
  IndustrialTechno = 0x842a,
  Darkwave = 0x9f37,
  UkGarage = 0x91f0,
  Style2StepGarage = 0xee19,
  SpeedGarage = 0x5cfd,
  FutureGarage = 0x00dd,
  UkBassline = 0xf65a,
  OldSkoolRave = 0xe55d,
  BleepBass = 0x83f3,
  RaveRevival = 0x80b6,
  RaveTechno = 0x6bc9,
};
struct DiceSelection { uint8_t genre, style; };

constexpr int kDiceRoles = 6;
constexpr int kDiceVariants = 16;
constexpr uint8_t kDiceVariantAuto = kDiceVariants;

int diceGenreCount();
const char* diceGenreName(int genre);
int diceStyleCount(int genre);
const char* diceStyleName(int genre, int style);
Style diceStyleKey(int genre, int style);
DiceSelection diceSelection(Style key);
Style diceLegacyStyleKey(int genre, int style);
const char* diceTrackName(int genre, int style, int track);
}  // namespace mt
