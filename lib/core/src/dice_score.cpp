#include "dice_score.h"
#include "arp_gen.h"
#include "gen_util.h"
#include "rng.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace mt::dice_detail {

struct TakePart {
  uint32_t rhythm = 0;
  const char* degrees = nullptr;
  uint16_t gate = 0;
  int8_t octaveShift = 0;
};

struct AuthoredTake {
  TakePart lead;
  TakePart answer = {};
  const char* harmony = nullptr;
};

namespace {

using T = Tone;
using S = Style;
using P = Pulse;
using K = ScaleType;
using A = Accent;
using HS = HarmonyStyle;
using DK = DrumKitStyle;
using GS = GrooveStyle;
using BS = BassStyle;
using LS = LeadStyle;
using PM = PhraseMode;

int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

constexpr uint32_t hits(uint16_t a, uint16_t b) { return uint32_t(a) | (uint32_t(b) << 16); }
constexpr TakePart part(uint16_t a, uint16_t b, const char* notes, uint16_t gate = 0,
                        int8_t octaveShift = 0) {
  return {hits(a, b), notes, gate, octaveShift};
}

struct StyleTakes {
  Style style;
  uint8_t leadRole;
  AuthoredTake takes[kCompositionFamilies];
};

constexpr StyleTakes styleTakes[] = {
#include "dice_takes.inc"
};

constexpr Line line(uint16_t a, uint16_t b, int8_t octave, uint16_t gate, uint8_t velocity,
                    Tone tone, const char* motif) {
  return {hits(a, b), octave, gate, velocity, tone, motif};
}

constexpr Score scores[] = {
  {S::DarkPsy, 150, 50, K::Phrygian, P::Straight,
   {{0x1111, 0, 0x4444, 0x0800}, {0x1111, 0, 0x4644, 0x8002}},
   {line(0xeeee, 0xeeee, 24, 73, 98, T::Sine, "000000000000000000000000"),
    line(0x0011, 0x0002, 48, 205, 90, T::PsySweep, "031"),
    line(0x2400, 0x0800, 60, 99, 88, T::Chirp, "7524"),
    line(0x0001, 0, 48, 255, 70, T::Drone, "0"),
    line(0x4000, 0x8000, 54, 150, 60, T::Swell, "15")}, "0000", 60, 0, A::Shaker},
  {S::DubTechno, 122, 52, K::Minor, P::Straight,
   {{0x1111, 0, 0x0444, 0x0020}, {0x1111, 0, 0x4444, 0x0080}},
   {line(0x0085, 0x0220, 24, 155, 90, T::Sine, "00050"),
    line(0x0808, 0x0040, 60, 71, 88, T::DubChord, "222"),
    line(0x0808, 0x0040, 60, 71, 68, T::DubChord, "666"),
    line(0x0808, 0x0040, 72, 82, 63, T::DubChord, "111"),
    line(0x0001, 0, 48, 255, 62, T::PwmPad, "4")}, "0000", 53, 1, A::Hat},
  {S::JumpUp, 172, 50, K::Minor, P::Backbeat,
   {{0x0401, 0x1010, 0x4444, 0}, {0x0201, 0x1010, 0x4484, 0x8000}},
   {line(0x0141, 0x0001, 24, 250, 100, T::Sine, "0005"),
    line(0x0141, 0x0000, 36, 145, 101, T::Growl, "031"),
    line(0, 0x0241, 48, 65, 90, T::Reese, "505"),
    line(0x0001, 0, 48, 255, 53, T::Stab, "2"),
    line(0, 0x1000, 48, 120, 57, T::GarageOrgan, "6")}, "0002", 46, 2, A::None},
#include "dice_scores.inc"
};
static_assert(sizeof(styleTakes) / sizeof(*styleTakes) + 1 == sizeof(scores) / sizeof(*scores),
              "Every style except the three-voice Dub score needs authored takes");

// -----------------------------------------------------------------------------
// Genre-authentic Style Profiles for all 46 styles
// -----------------------------------------------------------------------------
struct ProfileEntry {
  Style style;
  StyleProfile profile;
};

constexpr ProfileEntry profiles[] = {
  // Acid
  {S::Acid,              {5, K::Phrygian,     HS::StaticPedal,  DK::Classic808,    GS::FourFloor,    BS::Acid303,       LS::AcidCounter,   true,  false}},
  {S::AcidHouse,         {4, K::Dorian,       HS::DorianSoul,   DK::Classic808,    GS::FourFloor,    BS::Acid303,       LS::ChordComp,     true,  false}},
  {S::AcidBreaks,        {5, K::Minor,        HS::DnBModal,     DK::JungleBreak,   GS::JungleBreak,  BS::Acid303,       LS::AcidCounter,   false, false}},
  {S::AcidTechno,        {5, K::Minor,        HS::PhrygianDark, DK::Club909,       GS::FourFloor,    BS::Acid303,       LS::TechStab,      true,  false}},
  // Techno
  {S::WarehouseTechno,   {5, K::Minor,        HS::PhrygianDark, DK::Club909,       GS::FourFloor,    BS::TechnoPulse,   LS::TechStab,      true,  false}},
  {S::HypnoticTechno,    {5, K::Minor,        HS::DubModal,     DK::DubMinimal,    GS::DubMinimal,   BS::TechnoPulse,   LS::ArpSeq,        true,  true }},
  {S::DetroitTechno,     {5, K::Minor,        HS::DorianSoul,   DK::Classic808,    GS::FourFloor,    BS::FunkSync,      LS::MelodicHook,   true,  false}},
  {S::DubTechno,         {5, K::Dorian,       HS::DubModal,     DK::DubMinimal,    GS::DubMinimal,   BS::DubSub,        LS::DubPoly,       true,  false}},
  {S::Hardgroove,        {5, K::Dorian,       HS::DubModal,     DK::Hardgroove,    GS::Hardgroove,   BS::TechnoPulse,   LS::TechStab,      true,  false}},
  {S::MinimalTechno,     {5, K::Minor,        HS::DubModal,     DK::DubMinimal,    GS::DubMinimal,   BS::TechnoPulse,   LS::TechStab,      false, false}},
  // Drum & Bass
  {S::RollingDnb,        {4, K::Dorian,       HS::DnBModal,     DK::DnBHeavy,      GS::DnBRolling,   BS::SubLock,       LS::BassHook,      false, false}},
  {S::LiquidDnb,         {4, K::Minor,        HS::DorianSoul,   DK::DnBLiquid,     GS::DnBLiquid,    BS::SubLock,       LS::ChordComp,     false, false}},
  {S::Neurofunk,         {4, K::Minor,        HS::PhrygianDark, DK::DnBHeavy,      GS::DnBNeuro,     BS::ReeseMid,      LS::BassHook,      false, false}},
  {S::Jungle,            {5, K::Dorian,       HS::DnBModal,     DK::JungleBreak,   GS::JungleBreak,  BS::SubLock,       LS::RaveAnthem,    false, false}},
  {S::HalftimeDnb,       {5, K::Minor,        HS::PhrygianDark, DK::DnBLiquid,     GS::Halftime,     BS::SubLock,       LS::BassHook,      false, false}},
  {S::JumpUp,            {4, K::Phrygian,     HS::DnBModal,     DK::DnBHeavy,      GS::DnBNeuro,     BS::SubLock,       LS::BassHook,      false, false}},
  // Trance
  {S::ClassicTrance,     {5, K::Dorian,       HS::MinorAnthem,  DK::Club909,       GS::FourFloor,    BS::OffbeatBounce, LS::ArpSeq,        true,  false}},
  {S::ProgressiveTrance, {5, K::Minor,        HS::DorianSoul,   DK::Club909,       GS::FourFloor,    BS::TechnoPulse,   LS::MelodicHook,   true,  false}},
  {S::Uplifting,         {4, K::Minor,        HS::MajorLift,    DK::Club909,       GS::FourFloor,    BS::OffbeatBounce, LS::MelodicHook,   true,  false}},
  {S::Goa,               {5, K::Phrygian,     HS::PhrygianDark, DK::PsyTight,      GS::PsyKbbb,      BS::RollingKbbb,   LS::ArpSeq,        true,  false}},
  {S::DarkPsy,           {4, K::Locrian,      HS::PhrygianDark, DK::PsyTight,      GS::PsyKbbb,      BS::RollingKbbb,   LS::PsyCall,       false, false}},
  {S::FullOn,            {4, K::Phrygian,     HS::MinorAnthem,  DK::PsyTight,      GS::PsyKbbb,      BS::RollingKbbb,   LS::MelodicHook,   true,  false}},
  // Hardcore & Gabber
  {S::Gabber,            {8, K::Minor,        HS::StaticPedal,  DK::HardIndustrial,GS::GabberHard,   BS::GabberTail,    LS::RaveAnthem,    false, false}},
  {S::IndustrialHardcore,{8, K::Phrygian,     HS::PhrygianDark, DK::HardIndustrial,GS::Industrial,   BS::ReeseMid,      LS::IndustrialCall,false, false}},
  {S::HappyHardcore,     {5, K::Mixolydian,   HS::MajorLift,    DK::Club909,       GS::FourFloor,    BS::OffbeatBounce, LS::MelodicHook,   true,  false}},
  {S::BreakbeatHardcore, {5, K::Dorian,       HS::GarageMinor,  DK::JungleBreak,   GS::JungleBreak,  BS::SubLock,       LS::RaveAnthem,    false, false}},
  // IDM
  {S::Idm,               {10,K::Lydian,       HS::IdmColor,     DK::IdmMicro,      GS::IdmBroken,    BS::SubLock,       LS::IdmFrag,       false, false}},
  {S::Braindance,        {10,K::Dorian,       HS::IdmColor,     DK::IdmMicro,      GS::IdmBroken,    BS::FunkSync,      LS::IdmFrag,       false, false}},
  {S::ClicksCuts,        {8, K::Minor,        HS::IdmColor,     DK::IdmMicro,      GS::ClicksCuts,   BS::SubLock,       LS::IdmFrag,       false, true }},
  {S::PolyrhythmicIdm,   {8, K::Lydian,       HS::IdmColor,     DK::IdmMicro,      GS::Polyrhythm,   BS::TechnoPulse,   LS::IdmFrag,       false, true }},
  // Ambient
  {S::SpaceAmbient,      {8, K::Major,        HS::AmbientModal, DK::AmbientSoft,   GS::AmbientSparse,BS::DronePedal,    LS::AmbientDrift,  false, true }},
  {S::DarkAmbient,       {6, K::Locrian,      HS::PhrygianDark, DK::AmbientSoft,   GS::AmbientSparse,BS::DronePedal,    LS::AmbientDrift,  false, true }},
  {S::GenerativeAmbient, {8, K::Lydian,       HS::AmbientModal, DK::AmbientSoft,   GS::AmbientSparse,BS::DronePedal,    LS::AmbientDrift,  false, true }},
  {S::BerlinSchool,      {8, K::Dorian,       HS::MinorAnthem,  DK::AmbientSoft,   GS::AmbientSparse,BS::DronePedal,    LS::ArpSeq,        false, true }},
  // Industrial
  {S::ElectroIndustrial, {6, K::Minor,        HS::PhrygianDark, DK::HardIndustrial,GS::Industrial,   BS::EighthDrive,   LS::IndustrialCall,false, false}},
  {S::IndustrialTechno,  {5, K::Phrygian,     HS::PhrygianDark, DK::HardIndustrial,GS::Industrial,   BS::TechnoPulse,   LS::IndustrialCall,true,  false}},
  {S::Darkwave,          {6, K::HarmonicMinor,HS::MinorAnthem,  DK::DarkwaveDrum,  GS::DarkwaveBeat, BS::EighthDrive,   LS::MelodicHook,   false, false}},
  // UK Garage
  {S::UkGarage,          {4, K::Minor,        HS::DorianSoul,   DK::GarageSwing,   GS::SpeedGarage,  BS::FunkSync,      LS::ChordComp,     true,  false}},
  {S::Style2StepGarage,  {4, K::Dorian,       HS::DorianSoul,   DK::GarageSwing,   GS::Garage2Step,  BS::FunkSync,      LS::ChordComp,     false, false}},
  {S::SpeedGarage,       {4, K::Dorian,       HS::GarageMinor,  DK::GarageSwing,   GS::SpeedGarage,  BS::ReeseMid,      LS::ChordComp,     true,  false}},
  {S::FutureGarage,      {5, K::Dorian,       HS::GarageMinor,  DK::GarageSwing,   GS::Garage2Step,  BS::SubLock,       LS::IdmFrag,       false, false}},
  {S::UkBassline,        {4, K::Phrygian,     HS::DnBModal,     DK::GarageSwing,   GS::SpeedGarage,  BS::ReeseMid,      LS::ChordComp,     true,  false}},
  // Rave
  {S::OldSkoolRave,      {5, K::Dorian,       HS::GarageMinor,  DK::JungleBreak,   GS::JungleBreak,  BS::SubLock,       LS::RaveAnthem,    false, false}},
  {S::BleepBass,         {5, K::Minor,        HS::StaticPedal,  DK::Classic808,    GS::Garage2Step,  BS::SubLock,       LS::TechStab,      false, false}},
  {S::RaveRevival,       {5, K::Dorian,       HS::MinorAnthem,  DK::Club909,       GS::FourFloor,    BS::OffbeatBounce, LS::RaveAnthem,    true,  false}},
  {S::RaveTechno,        {5, K::Minor,        HS::PhrygianDark, DK::Club909,       GS::FourFloor,    BS::OffbeatBounce, LS::RaveAnthem,    true,  false}},
};
static_assert(sizeof(profiles) / sizeof(*profiles) == sizeof(scores) / sizeof(*scores),
              "Every style needs a StyleProfile");

// -----------------------------------------------------------------------------
// Utilities & Euclidean Rhythm Generator
// -----------------------------------------------------------------------------
int degree(char symbol) {
  return symbol >= 'a' && symbol <= 'g' ? -1 - (symbol - 'a') : symbol - '0';
}

bool isPeak(Section section) {
  return section == Section::Main || section == Section::Variation || section == Section::Drop;
}

bool isAnswer(Section section) {
  return section == Section::Variation || section == Section::Drop;
}

void writeNote(Step& st, int note, int velocity, int gate) {
  st.note = static_cast<uint8_t>(clampi(note, 0, 127));
  st.vel = static_cast<uint8_t>(clampi(velocity, 1, 127));
  putFx(st, Fx::GAT, gateValue(clampi(gate, 18, 800)));
}

// Euclidean rhythm E(k, steps) rotated by rot steps (16-step bitmask, bit 0 = step 0)
uint16_t euclid16(int k, int rot, int steps = 16) {
  if (k <= 0 || steps <= 0) return 0;
  if (k >= steps) return static_cast<uint16_t>((1u << steps) - 1u);
  uint16_t mask = 0;
  int bucket = 0;
  for (int i = 0; i < steps; ++i) {
    bucket += k;
    if (bucket >= steps) {
      bucket -= steps;
      const int pos = (i + rot) % steps;
      mask |= static_cast<uint16_t>(1u << pos);
    }
  }
  return mask;
}

uint16_t rot16(uint16_t m, int r) {
  r = ((r % 16) + 16) % 16;
  return static_cast<uint16_t>((m << r) | (m >> (16 - r)));
}

int chordFor(Style style, Tone tone, int role) {
  if (tone == T::RaveStab) return kChordPower;
  if (tone == T::PwmPad && role == 5 && style == S::LiquidDnb) return kChordNinth;
  if (tone == T::PwmPad || tone == T::StringPad) return kChordAdd9;
  if (tone == T::GarageOrgan && (style == S::UkGarage || style == S::SpeedGarage || style == S::AcidHouse))
    return kChordSeventh;
  if (tone == T::SoftKey && (style == S::Style2StepGarage || style == S::LiquidDnb))
    return kChordSeventh;
  if (tone == T::Pad && (style == S::SpaceAmbient || style == S::GenerativeAmbient))
    return kChordSus2;
  return -1;
}

bool isDarkStyle(const StyleProfile& prof) {
  return prof.harmony == HS::PhrygianDark || prof.harmony == HS::StaticPedal;
}

// -----------------------------------------------------------------------------
// Harmony Progression Pools & Smooth Voice Leading
// -----------------------------------------------------------------------------
struct ProgSpec {
  int8_t roots[4];
  uint8_t chords[4];
};

constexpr ProgSpec kProgStatic[] = {
  {{0, 0, 0, 0}, {kChordTriad, kChordTriad, kChordTriad, kChordSus4}},
  {{0, 0, 0, 4}, {kChordTriad, kChordTriad, kChordPower, kChordPower}},
  {{0, 0, 5, 6}, {kChordPower, kChordPower, kChordPower, kChordPower}},
  {{0, 0, 0, 6}, {kChordTriad, kChordTriad, kChordTriad, kChordTriad}},
  {{0, 0, 3, 4}, {kChordPower, kChordPower, kChordPower, kChordPower}},
  {{0, 0, 0, 1}, {kChordPower, kChordPower, kChordPower, kChordPower}},
};

constexpr ProgSpec kProgPhrygian[] = {
  {{0, 0, 0, 1}, {kChordTriad, kChordTriad, kChordTriad, kChordTriad}},
  {{0, 0, 5, 1}, {kChordPower, kChordPower, kChordTriad, kChordTriad}},
  {{0, 1, 0, 6}, {kChordPower, kChordPower, kChordPower, kChordPower}},
  {{0, 0, 3, 1}, {kChordTriad, kChordTriad, kChordTriad, kChordTriad}},
  {{0, 0, 6, 1}, {kChordPower, kChordPower, kChordPower, kChordPower}},
  {{0, 5, 3, 1}, {kChordPower, kChordTriad, kChordTriad, kChordPower}},
};

constexpr ProgSpec kProgDub[] = {
  {{0, 0, 3, 0}, {kChordNinth, kChordNinth, kChordSeventh, kChordNinth}},
  {{0, 0, 6, 0}, {kChordNinth, kChordNinth, kChordAdd9, kChordNinth}},
  {{0, 0, 5, 4}, {kChordSeventh, kChordSeventh, kChordSeventh, kChordSeventh}},
  {{0, 3, 0, 4}, {kChordNinth, kChordSeventh, kChordNinth, kChordSeventh}},
  {{0, 0, 1, 0}, {kChordSeventh, kChordSeventh, kChordAdd9, kChordSeventh}},
  {{0, 5, 3, 4}, {kChordNinth, kChordAdd9, kChordSeventh, kChordSeventh}},
};

constexpr ProgSpec kProgMinorAnthem[] = {
  {{0, 5, 2, 6}, {kChordTriad, kChordTriad, kChordTriad, kChordTriad}},
  {{0, 6, 5, 6}, {kChordTriad, kChordTriad, kChordAdd9, kChordTriad}},
  {{0, 3, 5, 4}, {kChordTriad, kChordTriad, kChordTriad, kChordTriad}},
  {{5, 6, 0, 0}, {kChordAdd9, kChordTriad, kChordTriad, kChordSus2}},
  {{0, 2, 6, 5}, {kChordTriad, kChordTriad, kChordTriad, kChordAdd9}},
  {{0, 5, 3, 4}, {kChordTriad, kChordAdd9, kChordTriad, kChordTriad}},
  {{0, 4, 5, 3}, {kChordTriad, kChordTriad, kChordTriad, kChordAdd9}},
  {{0, 3, 6, 2}, {kChordTriad, kChordTriad, kChordTriad, kChordTriad}},
};

constexpr ProgSpec kProgMajorLift[] = {
  {{0, 4, 5, 3}, {kChordTriad, kChordTriad, kChordTriad, kChordAdd9}},
  {{5, 3, 0, 4}, {kChordTriad, kChordAdd9, kChordTriad, kChordTriad}},
  {{0, 3, 5, 4}, {kChordAdd9, kChordTriad, kChordTriad, kChordTriad}},
  {{3, 4, 5, 0}, {kChordAdd9, kChordTriad, kChordTriad, kChordTriad}},
  {{0, 2, 3, 4}, {kChordTriad, kChordTriad, kChordAdd9, kChordTriad}},
  {{5, 4, 3, 4}, {kChordTriad, kChordTriad, kChordAdd9, kChordTriad}},
};

constexpr ProgSpec kProgDorianSoul[] = {
  {{0, 3, 5, 4}, {kChordNinth, kChordSeventh, kChordNinth, kChordSeventh}},
  {{1, 4, 0, 5}, {kChordNinth, kChordSeventh, kChordNinth, kChordSeventh}},
  {{0, 2, 3, 6}, {kChordSeventh, kChordNinth, kChordSeventh, kChordAdd9}},
  {{0, 5, 3, 4}, {kChordNinth, kChordNinth, kChordSeventh, kChordSeventh}},
  {{0, 3, 2, 1}, {kChordSeventh, kChordSeventh, kChordSeventh, kChordNinth}},
  {{3, 4, 2, 0}, {kChordNinth, kChordSeventh, kChordSeventh, kChordNinth}},
};

constexpr ProgSpec kProgGarageMinor[] = {
  {{0, 3, 5, 4}, {kChordSeventh, kChordSeventh, kChordAdd9, kChordSeventh}},
  {{0, 6, 5, 4}, {kChordNinth, kChordSeventh, kChordSeventh, kChordSeventh}},
  {{0, 2, 5, 6}, {kChordSeventh, kChordAdd9, kChordSeventh, kChordSeventh}},
  {{5, 4, 0, 3}, {kChordSeventh, kChordSeventh, kChordNinth, kChordSeventh}},
  {{0, 3, 6, 5}, {kChordSeventh, kChordSeventh, kChordAdd9, kChordSeventh}},
  {{0, 5, 3, 6}, {kChordNinth, kChordSeventh, kChordSeventh, kChordAdd9}},
};

constexpr ProgSpec kProgDnBModal[] = {
  {{0, 0, 5, 6}, {kChordTriad, kChordTriad, kChordTriad, kChordTriad}},
  {{0, 0, 3, 4}, {kChordSeventh, kChordSeventh, kChordSeventh, kChordSeventh}},
  {{0, 5, 3, 4}, {kChordTriad, kChordTriad, kChordTriad, kChordAdd9}},
  {{0, 5, 0, 6}, {kChordTriad, kChordTriad, kChordTriad, kChordTriad}},
  {{0, 3, 6, 5}, {kChordSeventh, kChordSeventh, kChordSeventh, kChordSeventh}},
  {{0, 3, 0, 4}, {kChordTriad, kChordAdd9, kChordTriad, kChordTriad}},
};

constexpr ProgSpec kProgAmbient[] = {
  {{0, 4, 0, 3}, {kChordSus2, kChordAdd9, kChordSus2, kChordAdd9}},
  {{0, 1, 0, 4}, {kChordAdd9, kChordSus2, kChordAdd9, kChordSus2}},
  {{0, 5, 3, 4}, {kChordNinth, kChordAdd9, kChordSus2, kChordAdd9}},
  {{0, 2, 4, 0}, {kChordSus2, kChordAdd9, kChordSus2, kChordAdd9}},
  {{0, 0, 3, 2}, {kChordAdd9, kChordSus2, kChordAdd9, kChordSus2}},
  {{0, 3, 5, 4}, {kChordSus2, kChordAdd9, kChordNinth, kChordSus2}},
};

constexpr ProgSpec kProgIdm[] = {
  {{0, 3, 1, 4}, {kChordNinth, kChordAdd9, kChordSeventh, kChordSus2}},
  {{0, 5, 2, 3}, {kChordSeventh, kChordNinth, kChordAdd9, kChordSeventh}},
  {{0, 1, 4, 2}, {kChordAdd9, kChordSus2, kChordSeventh, kChordNinth}},
  {{0, 4, 2, 5}, {kChordNinth, kChordSeventh, kChordAdd9, kChordSeventh}},
  {{0, 2, 5, 4}, {kChordSeventh, kChordAdd9, kChordNinth, kChordSus2}},
  {{0, 6, 3, 4}, {kChordNinth, kChordAdd9, kChordSeventh, kChordSeventh}},
};

uint8_t smoothInversion(int rootNote, uint8_t chordTypeId, int refCenter, uint8_t scaleRoot, ScaleType scale) {
  uint8_t bestInv = 0;
  int bestDist = 9999;
  for (uint8_t inv = 0; inv < 4; ++inv) {
    uint8_t tones[4];
    const int n = chordNotes(static_cast<uint8_t>(clampi(rootNote, 24, 96)),
                             chordValue(chordTypeId, inv), scaleRoot, scale, tones);
    if (!n) continue;
    int sum = 0;
    for (int i = 0; i < n; ++i) sum += tones[i];
    const int dist = std::abs(sum / n - refCenter);
    if (dist < bestDist) { bestDist = dist; bestInv = inv; }
  }
  return bestInv;
}

int chordSlotAt(int at, int patLen, const Composition& plan) {
  if (patLen <= 16) return (at / 8) % 2;
  if (patLen <= 32) return plan.slowHarmony ? (at / 16) % 2 : (at / 8) % 4;
  if (patLen <= 64) return plan.slowHarmony ? ((at / 32) % 2) * 2 : (at / 16) % 4;
  return (at / 32) % 4;
}

int voiceLeadPitch(int baseOctave, int root, ScaleType scale, int chordRootDeg,
                   int contourDeg, bool snapChordTone, bool /*allowTension*/) {
  const int width = std::max(1, scaleDegrees(scale));
  const int center = baseOctave + root;
  const int target = moveDegrees(center, contourDeg, root, scale);
  if (!snapChordTone) return clampi(target, 24, 108);

  // Snap strong beats strictly to consonant triad tones (root, 3rd, 5th) of the active chord.
  const int c0 = ((chordRootDeg % width) + width) % width;
  const int c1 = (c0 + 2) % width;
  const int c2 = (c0 + 4) % width;

  int bestNote = target;
  int bestErr = 999;
  for (int delta = -2; delta <= 2; ++delta) {
    const int candDeg = contourDeg + delta;
    const int mod = ((candDeg % width) + width) % width;
    if (mod != c0 && mod != c1 && mod != c2) continue;
    const int note = moveDegrees(center, candDeg, root, scale);
    const int err = std::abs(note - target);
    if (err < bestErr) { bestErr = err; bestNote = note; }
  }
  return clampi(bestNote, 24, 108);
}

int clampOctave(int note, int lo, int hi) {
  while (note < lo) note += 12;
  while (note > hi) note -= 12;
  return note;
}

// -----------------------------------------------------------------------------
// 1. Style-Coherent Dynamic Ensemble Builder (swaps instruments across concepts!)
// -----------------------------------------------------------------------------
void buildEnsemble(const Score& style, const StyleProfile& prof, Composition& plan, Rng& rng) {
  for (int i = 0; i < 5; ++i) plan.voiceTone[i] = style.voices[i].tone;
  if (!plan.variety || style.style == S::DubTechno) return;

  const int c = plan.archetype;
  switch (style.style) {
    case S::Uplifting: {
      // Pure uplifting trance palette: supersaws, emotional plucks, piano/keys, lush strings & bells (no harsh acid)
      static constexpr Tone presets[4][4] = {
        {T::TranceLead, T::StringPad, T::Bell,    T::PwmPad},
        {T::Pluck,      T::PwmPad,    T::Bright,  T::Swell},
        {T::SoftKey,    T::TranceLead,T::StringPad,T::Bell},
        {T::Bright,     T::Pluck,     T::PwmPad,  T::StringPad},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    case S::ClassicTrance:
    case S::ProgressiveTrance: {
      static constexpr Tone presets[4][4] = {
        {T::TranceLead, T::StringPad, T::Bell,    T::PwmPad},
        {T::Pluck,      T::PwmPad,    T::Bright,  T::Swell},
        {T::Acid,       T::StringPad, T::Glass,   T::Bell},
        {T::Bright,     T::Pluck,     T::PwmPad,  T::SoftKey},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    case S::Goa:
    case S::FullOn: {
      static constexpr Tone presets[4][4] = {
        {T::TranceLead, T::PsySweep, T::StringPad, T::Glass},
        {T::Acid,       T::Chirp,    T::Drone,     T::Pluck},
        {T::PsySweep,   T::Acid,     T::PwmPad,    T::Bell},
        {T::Bright,     T::Pluck,    T::Swell,     T::Chirp},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    case S::DarkPsy: {
      static constexpr Tone presets[4][4] = {
        {T::PsySweep, T::Chirp,    T::Drone, T::Swell},
        {T::Growl,    T::Glass,    T::Noise, T::Chirp},
        {T::Acid,     T::PsySweep, T::Drone, T::Glass},
        {T::Chirp,    T::Acid,     T::Swell, T::Noise},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    case S::MinimalTechno: {
      // Dry, surgical minimal palette — no thick lush pads
      static constexpr Tone presets[4][4] = {
        {T::Pluck,  T::Glass,    T::Stab,   T::Noise},
        {T::Reed,   T::Pluck,    T::Chirp,  T::Drone},
        {T::Stab,   T::Glass,    T::Reed,   T::Noise},
        {T::Acid,   T::Pluck,    T::Glass,  T::Chirp},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    case S::WarehouseTechno:
    case S::HypnoticTechno:
    case S::Hardgroove: {
      static constexpr Tone presets[4][4] = {
        {T::Stab,     T::Glass,    T::Drone,    T::Noise},
        {T::Acid,     T::Pluck,    T::Swell,    T::Chirp},
        {T::Reed,     T::DubChord, T::Bell,     T::Drone},
        {T::Pluck,    T::Stab,     T::PwmPad,   T::Glass},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    case S::DetroitTechno: {
      static constexpr Tone presets[4][4] = {
        {T::Bright,      T::SoftKey,    T::Bell,     T::PwmPad},
        {T::SoftKey,     T::Pluck,      T::Glass,    T::StringPad},
        {T::GarageOrgan, T::Bright,     T::Reed,     T::PwmPad},
        {T::Pluck,       T::SoftKey,    T::Bell,     T::Swell},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      if (c == 1 || c == 3) plan.voiceTone[0] = T::Sine;
      break;
    }
    case S::LiquidDnb: {
      static constexpr Tone auxPresets[4][2] = {
        {T::Reed,   T::Bell},
        {T::Pluck,  T::Glass},
        {T::Bright, T::Swell},
        {T::Bell,   T::Pluck},
      };
      plan.voiceTone[1] = T::SoftKey;
      plan.voiceTone[2] = auxPresets[c][0];
      plan.voiceTone[3] = auxPresets[c][1];
      plan.voiceTone[4] = T::PwmPad;
      break;
    }
    case S::RollingDnb:
    case S::Neurofunk:
    case S::JumpUp:
    case S::HalftimeDnb: {
      static constexpr Tone presets[4][4] = {
        {T::Reese,    T::Growl,       T::Stab,      T::Glass},
        {T::Growl,    T::Reese,       T::Chirp,     T::GarageOrgan},
        {T::PsySweep, T::Pluck,       T::PwmPad,    T::Glass},
        {T::Stab,     T::Reese,       T::Noise,     T::Bell},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      if (style.style == S::JumpUp && c == 3) {
        plan.voiceTone[1] = T::Growl;
        plan.voiceTone[2] = T::Stab;
        plan.voiceTone[3] = T::GarageOrgan;
      }
      break;
    }
    case S::Jungle:
    case S::BreakbeatHardcore:
    case S::OldSkoolRave:
    case S::RaveRevival:
    case S::RaveTechno: {
      static constexpr Tone presets[4][4] = {
        {T::RaveStab,    T::GarageOrgan, T::Bright,    T::StringPad},
        {T::TranceLead,  T::Pluck,       T::PwmPad,    T::Bell},
        {T::SoftKey,     T::RaveStab,    T::Bright,    T::Swell},
        {T::Acid,        T::RaveStab,    T::Glass,     T::StringPad},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      if (style.style == S::Jungle) {
        plan.voiceTone[1] = T::Swell;
        plan.voiceTone[2] = (c & 1) ? T::RaveStab : T::Stab;
        plan.voiceTone[3] = (c < 2) ? T::Pluck : T::GarageOrgan;
        plan.voiceTone[4] = (c & 1) ? T::StringPad : T::PwmPad;
      }
      break;
    }
    case S::AcidHouse: {
      // Chicago/UK Acid House: 303 + house organs, pianos, warm stabs & strings (never dark psy/drone)
      static constexpr Tone presets[4][4] = {
        {T::GarageOrgan, T::SoftKey,  T::Stab,      T::Bell},
        {T::SoftKey,     T::Pluck,    T::PwmPad,    T::GarageOrgan},
        {T::Stab,        T::GarageOrgan, T::StringPad, T::Bell},
        {T::Pluck,       T::SoftKey,  T::Swell,     T::Reed},
      };
      plan.voiceTone[0] = T::Acid;
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    case S::Acid:
    case S::AcidBreaks:
    case S::AcidTechno: {
      // Raw underground Acid / Acid Techno / Acid Breaks (never cheesy house organ)
      static constexpr Tone presets[4][4] = {
        {T::Stab,     T::Reed,     T::Drone,   T::Noise},
        {T::Pluck,    T::Glass,    T::Swell,   T::Chirp},
        {T::PsySweep, T::Stab,     T::Drone,   T::Glass},
        {T::Reed,     T::Pluck,    T::Noise,   T::Stab},
      };
      plan.voiceTone[0] = T::Acid;
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    case S::FutureGarage: {
      // Atmospheric Burial-style Future Garage
      static constexpr Tone presets[4][4] = {
        {T::PsySweep, T::PwmPad,    T::Swell,  T::Noise},
        {T::SoftKey,  T::Glass,     T::PwmPad, T::Swell},
        {T::Bell,     T::PsySweep,  T::StringPad, T::Noise},
        {T::Pluck,    T::SoftKey,   T::Swell,  T::PwmPad},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    case S::UkGarage:
    case S::Style2StepGarage:
    case S::SpeedGarage:
    case S::UkBassline: {
      // Authentic UKG / 2-Step / Speed Garage / Bassline (organs, EPs, plucks, stabs)
      static constexpr Tone presets[4][4] = {
        {T::GarageOrgan, T::SoftKey,  T::Pluck,  T::PwmPad},
        {T::SoftKey,     T::GarageOrgan, T::Bell, T::Swell},
        {T::Stab,        T::Pluck,    T::Reed,   T::StringPad},
        {T::GarageOrgan, T::Reed,     T::SoftKey,T::Bell},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      if (style.style == S::Style2StepGarage && c == 0) {
        plan.voiceTone[1] = T::SoftKey;
        plan.voiceTone[2] = T::Reed;
      }
      if (style.style == S::UkBassline && c == 1) {
        plan.voiceTone[2] = T::Pluck;
      }
      break;
    }
    case S::BleepBass: {
      // Minimal Sheffield Bleep & Bass: deep sub + clear high bleeps + sparse metallic/noise accents
      static constexpr Tone presets[4][4] = {
        {T::Bell,   T::Glass,  T::Reed,  T::Noise},
        {T::Glass,  T::Bell,   T::Pluck, T::Drone},
        {T::Pluck,  T::Bell,   T::Glass, T::Noise},
        {T::Bell,   T::Pluck,  T::Stab,  T::Reed},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    case S::Idm:
    case S::Braindance:
    case S::PolyrhythmicIdm:
    case S::ClicksCuts: {
      static constexpr Tone presets[4][4] = {
        {T::SoftKey, T::Glass,  T::PwmPad,    T::Noise},
        {T::Pluck,   T::Bell,   T::StringPad, T::Reed},
        {T::Acid,    T::Pluck,  T::Swell,     T::Glass},
        {T::Bell,    T::Reed,   T::Drone,     T::SoftKey},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      if (style.style == S::Braindance && (c & 1)) plan.voiceTone[0] = T::Acid;
      if (style.style == S::ClicksCuts) {
        plan.voiceTone[1] = (c & 1) ? T::Glass : T::Pluck;
        plan.voiceTone[2] = (c & 1) ? T::Pluck : T::Glass;
      }
      break;
    }
    case S::SpaceAmbient:
    case S::DarkAmbient:
    case S::GenerativeAmbient:
    case S::BerlinSchool: {
      static constexpr Tone presets[4][4] = {
        {T::PwmPad,    T::Swell,     T::Bell,   T::Noise},
        {T::StringPad, T::SoftKey,   T::Glass,  T::Drone},
        {T::Pluck,     T::PwmPad,    T::Bell,   T::Swell},
        {T::Reed,      T::StringPad, T::Glass,  T::Pad},
      };
      if (style.style == S::BerlinSchool) {
        plan.voiceTone[1] = (c == 0) ? T::Reed : (c == 1 ? T::Pluck : (c == 2 ? T::Acid : T::Bright));
        plan.voiceTone[2] = (c & 1) ? T::PwmPad : T::StringPad;
        plan.voiceTone[3] = (c < 2) ? T::Bell : T::Glass;
        plan.voiceTone[4] = T::Swell;
      } else if (style.style == S::DarkAmbient) {
        static constexpr Tone darkAmb[4][4] = {
          {T::Drone,  T::Swell,  T::Glass,  T::Noise},
          {T::Swell,  T::Drone,  T::Noise,  T::Glass},
          {T::Drone,  T::Noise,  T::Swell,  T::Bell},
          {T::Swell,  T::Glass,  T::Drone,  T::Noise},
        };
        for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = darkAmb[c][i];
      } else {
        for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      }
      break;
    }
    case S::Darkwave: {
      // Cold 80s post-punk/synthwave: chorus leads, PWM strings, reeds, soft keys
      static constexpr Tone presets[4][4] = {
        {T::Bright,   T::PwmPad,    T::Reed,   T::Swell},
        {T::Reed,     T::StringPad, T::Bell,   T::PwmPad},
        {T::SoftKey,  T::StringPad, T::Bright, T::Swell},
        {T::Bright,   T::SoftKey,   T::PwmPad, T::Bell},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    case S::HappyHardcore: {
      // Euphoric 90s Happy Hardcore: supersaws, house piano, bright leads, organs
      static constexpr Tone presets[4][4] = {
        {T::TranceLead, T::SoftKey,   T::GarageOrgan, T::PwmPad},
        {T::Bright,     T::RaveStab,  T::SoftKey,     T::StringPad},
        {T::TranceLead, T::Pluck,     T::SoftKey,     T::Bell},
        {T::SoftKey,    T::TranceLead,T::GarageOrgan, T::PwmPad},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    case S::Gabber:
    case S::IndustrialHardcore:
    case S::IndustrialTechno:
    case S::ElectroIndustrial: {
      // Harsh, aggressive industrial/gabber palette (Hoover, sync, MS-20, rave stabs)
      static constexpr Tone presets[4][4] = {
        {T::Growl,    T::Stab,     T::Noise,  T::Glass},
        {T::RaveStab, T::Chirp,    T::Drone,  T::Glass},
        {T::Acid,     T::RaveStab, T::Noise,  T::Chirp},
        {T::Stab,     T::Glass,    T::Drone,  T::Growl},
      };
      for (int i = 0; i < 4; ++i) plan.voiceTone[i + 1] = presets[c][i];
      break;
    }
    default:
      break;
  }
  (void)prof;
  (void)rng;
}

// -----------------------------------------------------------------------------
// 2. Authored Musical 2-Bar Motif Engine (A phrase [0..7] + B answer [8..15])
// -----------------------------------------------------------------------------
void buildMotif(const StyleProfile& prof, Composition& plan, Rng& rng) {
  const bool dark = isDarkStyle(prof);
  plan.motifLen = 8;  // bar-locked 8-note A phrase (0..7) + 8-note B answer (8..15)

  // Melodic / Anthem / Soul / Trance / Rave / UKG / Darkwave hooks (real singable contours!)
  static constexpr int8_t kBrightHooks[][16] = {
    // 0: Classic euphoric arch
    {0, 2, 4, 7, 4, 2, 0, 4,   5, 4, 2, 0, 2, 4, 2, 0},
    // 1: Singable pop/trance hook
    {4, 4, 5, 4, 2, 0, 2, 4,   4, 5, 7, 5, 4, 2, 0, 0},
    // 2: Climbing anthem
    {0, 4, 4, 2, 4, 5, 4, 2,   0, 4, 7, 5, 4, 2, 1, 0},
    // 3: Emotional descending sigh
    {7, 5, 4, 2, 4, 5, 4, 0,   7, 5, 4, 2, 1, 2, 0, 0},
    // 4: Sticky rhythmic motif
    {0, 0, 4, 2, 0, 4, 5, 4,   2, 2, 5, 4, 2, 0, -1, 0},
    // 5: Flowing wave melody
    {4, 2, 0, 2, 4, 7, 5, 4,   2, 0, -1, 0, 2, 4, 2, 0},
    // 6: Call-response lift
    {0, 2, 4, 4, 5, 4, 2, 0,   4, 5, 7, 7, 5, 4, 2, 0},
    // 7: Soul / Dorian hook
    {2, 4, 7, 4, 2, 4, 0, 2,   2, 4, 5, 4, 2, 1, 0, 0},
    // 8: Classic trance / Berlin-school arp
    {0, 4, 7, 4, 0, 5, 7, 5,   0, 3, 7, 3, 2, 4, 2, 0},
    // 9: Falling-and-rebounding arp
    {7, 4, 2, 4, 7, 4, 5, 4,   5, 2, 0, 2, 4, 2, 1, 0},
    // 10: Pentatonic joyful hook
    {0, 2, 4, 2, 5, 4, 2, 0,   0, 2, 4, 7, 5, 4, 2, 0},
    // 11: Melancholic darkwave melody
    {4, 2, 4, 5, 4, 2, 1, 2,   4, 2, 0, 2, 1, -1, 0, 0},
  };

  // Dark / Phrygian / Techno / Acid / Neuro / Industrial / Psy riffs (hypnotic & tense!)
  static constexpr int8_t kDarkHooks[][16] = {
    // 0: Classic Phrygian b2 dark riff
    {0, 0, 1, 0, 0, 4, 3, 1,   0, 0, 1, 3, 4, 3, 1, 0},
    // 1: Menacing neuro / industrial hook
    {0, 4, 3, 0, 0, 1, 0, -1,  0, 4, 5, 4, 3, 1, 0, 0},
    // 2: Hypnotic warehouse ostinato
    {0, 0, 0, 3, 0, 0, 4, 3,   0, 0, 1, 0, 4, 3, 1, 0},
    // 3: Dark descending riff
    {4, 3, 1, 0, 1, 3, 1, 0,   4, 5, 4, 3, 1, 0, -1, 0},
    // 4: Octave-jump acid / psy sequence
    {0, 7, 4, 3, 0, 7, 5, 4,   0, 7, 4, 3, 1, 3, 1, 0},
    // 5: Minimal hypnotic 2-3 note cell
    {0, 2, 0, 4, 0, 2, 3, 2,   0, 2, 4, 5, 4, 2, 1, 0},
    // 6: Dark fifth pedal + minor drop
    {0, 4, 4, 3, 0, 4, 1, 0,   0, 5, 4, 3, 1, 0, -1, 0},
    // 7: Driving minor techno sequence
    {0, 2, 3, 0, 4, 3, 2, 0,   0, 2, 3, 5, 4, 2, 1, 0},
  };

  const int idx = dark ? int((plan.melodyStyle + rng.below(8)) % 8)
                       : int((plan.melodyStyle * 2 + rng.below(12)) % 12);
  const int8_t* src = dark ? kDarkHooks[idx] : kBrightHooks[idx];

  // Optional clean diatonic shift (0 or +2 third-up on bright hooks; 0 on dark pedal riffs)
  const int shift = (!dark && rng.below(4) == 0) ? 2 : 0;
  for (int i = 0; i < 16; ++i) {
    plan.motifDeg[i] = static_cast<int8_t>(clampi(int(src[i]) + shift, -2, 10));
  }

  // Subtle single-note ornament in the B-answer half (never breaks the A hook!)
  const int ornPos = 9 + rng.below(5);
  const int ornDelta = rng.below(2) ? 1 : -1;
  if (std::abs(int(plan.motifDeg[ornPos] + ornDelta) - int(plan.motifDeg[ornPos - 1])) <= 3) {
    plan.motifDeg[ornPos] = static_cast<int8_t>(clampi(int(plan.motifDeg[ornPos]) + ornDelta, -2, 10));
  }
}

// -----------------------------------------------------------------------------
// 3. Kick Mask & Full 4-Track Procedural Rhythm Score (T1, T3, T4, T5, T6!)
// -----------------------------------------------------------------------------
struct KickPair { uint16_t bar0, bar1; };

constexpr KickPair kKickFour[] = {
  {0x1111, 0x1111}, {0x1111, 0x5111}, {0x1111, 0x9111}, {0x1111, 0x3111},
  {0x1111, 0x1111}, {0x1111, 0x1511}, {0x1111, 0x1111}, {0x1111, 0x5111},
};
// Diverse DnB kick grooves (all keep beat 1 anchor on step 0, stay clear of snare at 4 & 12)
constexpr KickPair kKickDnb[] = {
  {0x0401, 0x0401},  // classic 2-step
  {0x0409, 0x0201},  // early syncopation + pulled back bar 2
  {0x0201, 0x4401},  // late beat-4 pickup
  {0x0441, 0x0481},  // rolling double-kick
  {0x0081, 0x0401},  // sparse liquid pocket
  {0x0401, 0x2409},  // driving neuro roller
  {0x0421, 0x0201},  // offbeat stepper
  {0x0041, 0x4201},  // open half-step bounce
};
constexpr KickPair kKickJungle[] = {
  {0x0441, 0x4281}, {0x0405, 0x0481}, {0x0841, 0x4401}, {0x0441, 0x0241},
  {0x0401, 0x4481}, {0x0241, 0x4081},
};
constexpr KickPair kKickHalftime[] = {
  {0x0041, 0x1001}, {0x0001, 0x4041}, {0x0021, 0x1001}, {0x0041, 0x0001},
  {0x4001, 0x1041}, {0x0009, 0x4001},
};
constexpr KickPair kKick2Step[] = {
  {0x0201, 0x4081}, {0x0081, 0x0801}, {0x0401, 0x0281}, {0x0041, 0x4001},
  {0x0201, 0x0881}, {0x0081, 0x4201},
};
constexpr KickPair kKickDarkwave[] = {
  {0x0101, 0x0501}, {0x0101, 0x4101}, {0x0501, 0x0501}, {0x2101, 0x0501},
};
constexpr KickPair kKickIdm[] = {
  {0x0809, 0x1041}, {0x8109, 0x0481}, {0x0421, 0x2081}, {0x0201, 0x4811},
  {0x1005, 0x0441}, {0x0841, 0x2009},
};

void computeKickMask(const Score& style, const StyleProfile& prof, Composition& plan) {
  if (!plan.variety) {
    for (int b = 0; b < 4; ++b) plan.kickMask[b] = style.bars[b & 1].kick;
    return;
  }
  const auto gs = prof.groove;
  uint16_t k0 = style.bars[0].kick, k1 = style.bars[1].kick;
  switch (gs) {
    case GS::PsyKbbb:
    case GS::GabberHard:
      k0 = k1 = 0x1111;
      break;
    case GS::FourFloor:
    case GS::DubMinimal:
    case GS::Hardgroove:
    case GS::SpeedGarage: {
      const auto& p = kKickFour[plan.kickVar % 8];
      k0 = p.bar0;
      k1 = (gs == GS::DubMinimal) ? 0x1111 : (plan.drumMode == 4 ? p.bar1 : 0x1111);
      break;
    }
    case GS::DnBRolling:
    case GS::DnBLiquid:
    case GS::DnBNeuro: {
      const auto& p = kKickDnb[plan.kickVar % 8];
      k0 = p.bar0;
      k1 = p.bar1;
      break;
    }
    case GS::JungleBreak: {
      const auto& p = kKickJungle[plan.kickVar % 6];
      k0 = p.bar0;
      k1 = p.bar1;
      break;
    }
    case GS::Halftime: {
      const auto& p = kKickHalftime[plan.kickVar % 6];
      k0 = p.bar0;
      k1 = p.bar1;
      break;
    }
    case GS::Garage2Step: {
      const auto& p = kKick2Step[plan.kickVar % 6];
      k0 = p.bar0;
      k1 = p.bar1;
      break;
    }
    case GS::DarkwaveBeat: {
      const auto& p = kKickDarkwave[plan.kickVar % 4];
      k0 = p.bar0;
      k1 = p.bar1;
      break;
    }
    case GS::IdmBroken: {
      const auto& p = kKickIdm[plan.kickVar % 6];
      k0 = p.bar0;
      k1 = p.bar1;
      break;
    }
    case GS::Industrial:
      if (style.pulse == P::Straight) { k0 = 0x1111; k1 = (plan.kickVar & 1) ? 0x5111 : 0x1111; }
      else { const auto& p = kKickJungle[plan.kickVar % 6]; k0 = p.bar0; k1 = p.bar1; }
      break;
    case GS::Polyrhythm:
      k0 = 0x1111;
      k1 = (plan.kickVar & 1) ? 0x1111 : 0x0911;
      break;
    case GS::ClicksCuts:
      k0 = (plan.kickVar & 1) ? 0x0001 : 0x0101;
      k1 = (plan.kickVar & 2) ? 0x0000 : 0x0040;
      break;
    case GS::AmbientSparse:
      k0 = k1 = 0;
      break;
  }
  plan.kickMask[0] = k0;
  plan.kickMask[1] = k1;
  plan.kickMask[2] = k0;
  plan.kickMask[3] = k1;
}

// Compute unique, coordinated 4-bar rhythms for Lead (T3), Answer (T4), and Aux (T5, T6)!
void computeTrackRhythms(const Score& style, Composition& plan, Rng& rng) {
  if (!plan.variety) {
    const uint32_t lr = style.voices[plan.leadRole - 1].rhythm;
    const uint32_t ar = style.voices[plan.answerRole - 1].rhythm;
    for (int b = 0; b < 4; ++b) {
      plan.leadMask[b] = uint16_t((b & 1) ? (lr >> 16) : (lr & 0xffffu));
      plan.answerMask[b] = uint16_t((b & 1) ? (ar >> 16) : (ar & 0xffffu));
    }
    for (int k = 0; k < 2; ++k) {
      const uint32_t r = style.voices[3 + k].rhythm;
      for (int b = 0; b < 4; ++b)
        plan.auxMask[k][b] = uint16_t((b & 1) ? (r >> 16) : (r & 0xffffu));
    }
    return;
  }

  // 1) Lead Rhythm (4 bars) — curated groove-locked musical phrase cells (never drunk random rotations!)
  static constexpr uint16_t kRhyCantabile[][2] = {
    {0x1149, 0x0149},  // 0,3,6,8,12 | 0,3,6,8 (classic trance/pop dotted-8th hook)
    {0x1451, 0x0451},  // 0,4,6,10,12 | 0,4,6,10
    {0x4509, 0x0509},  // 0,3,8,10,14 | 0,3,8,10
    {0x1141, 0x4141},  // 0,6,8,12 | 0,6,8,14 (spacious singing lead)
    {0x0911, 0x0149},  // 0,4,8,11 | 0,3,6,8
    {0x1441, 0x0411},  // 0,6,10,12 | 0,4,10
    {0x4109, 0x0111},  // 0,3,8,14 | 0,4,8
    {0x1105, 0x0145},  // 0,2,8,12 | 0,2,6,8
    {0x0541, 0x4541},  // 0,6,8,10 | 0,6,8,10,14
    {0x1049, 0x0409},  // 0,3,6,12 | 0,3,10
  };
  static constexpr uint16_t kRhySyncopated[][2] = {
    {0x1449, 0x4449},  // 0,3,6,10,12 | 0,3,6,10,14 (tresillo groove)
    {0x5245, 0x1245},  // 0,2,6,9,12,14 | 0,2,6,9,12
    {0x4944, 0x1144},  // 2,6,8,11,14 | 2,6,8,12 (funky offbeat)
    {0x4489, 0x0489},  // 0,3,7,10,14 | 0,3,7,10
    {0x1251, 0x4251},  // 0,4,6,9,12 | 0,4,6,9,14
    {0x4949, 0x0949},  // 0,3,6,8,11,14 | 0,3,6,8,11
    {0x2449, 0x0449},  // 0,3,6,10,13 | 0,3,6,10
    {0x4454, 0x0454},  // 2,4,6,10,14 | 2,4,6,10
    {0x1125, 0x4125},  // 0,2,5,8,12 | 0,2,5,8,14
    {0x4521, 0x0521},  // 0,5,8,10,14 | 0,5,8,10
  };
  static constexpr uint16_t kRhyArp[][2] = {
    {0x5555, 0x5555},  // driving 8ths
    {0x5d55, 0x5555},  // 8ths + 16th turnaround
    {0xeeee, 0xeeae},  // rolling off-kick 16ths
    {0x5757, 0x5755},  // galloping trance/Berlin arp
    {0x7777, 0x7775},  // dotted-16th driving arp
    {0x4924, 0x4924},  // hypnotic 3-step ostinato
    {0x5545, 0x55d5},  // breathing 8th sequence
    {0x6b6b, 0x6b69},  // syncopated 16th sequence
    {0x4444, 0x4444},  // crisp offbeat 8ths
    {0x5555, 0x1555},  // 8ths with bar-2 breath
  };
  static constexpr uint16_t kRhyStab[][2] = {
    {0x0241, 0x0241},  // classic house/rave 0, 6, 9
    {0x0841, 0x0840},  // 0, 6, 11 | 6, 11
    {0x0049, 0x0409},  // 0, 3, 6 | 0, 3, 10
    {0x0409, 0x0049},  // 0, 3, 10 | 0, 3, 6
    {0x0240, 0x0840},  // classic UKG/2-step 6, 9 | 6, 11
    {0x0424, 0x0204},  // 2, 5, 10 | 2, 9
    {0x0888, 0x0808},  // 3, 7, 11 | 3, 11
    {0x1041, 0x0041},  // 0, 6, 12 | 0, 6
    {0x0141, 0x0109},  // 0, 6, 8 | 0, 3, 8
    {0x0444, 0x0044},  // 2, 6, 10 | 2, 6
  };
  static constexpr uint16_t kRhyCallRest[][2] = {
    {0x1149, 0x0001}, {0x4509, 0x0001}, {0x1449, 0x0004}, {0x1251, 0x0001},
    {0x4949, 0x0001}, {0x0541, 0x1000}, {0x1105, 0x0001}, {0x4489, 0x0001},
  };

  uint16_t b0 = 0, b1 = 0;
  const bool ambient = style.pulse == P::Drone && style.style != S::BerlinSchool;
  if (ambient) {
    const int s0 = rng.below(4) * 4;
    const int s1 = rng.below(4) * 4;
    b0 = uint16_t(1u << s0);
    b1 = (rng.below(3) == 0) ? 0 : uint16_t(1u << s1);
  } else if (style.style == S::HypnoticTechno) {
    static constexpr uint16_t kHyp[][2] = {
      {0x0449, 0x0449}, {0x0249, 0x0249}, {0x0545, 0x0545}, {0x0491, 0x0491}
    };
    const int pick = rng.below(4);
    b0 = kHyp[pick][0];
    b1 = kHyp[pick][1];
  } else if (style.style == S::BleepBass || style.style == S::MinimalTechno) {
    static constexpr uint16_t kMin[][2] = {
      {0x0404, 0x0040}, {0x0044, 0x0400}, {0x0401, 0x0040}, {0x0804, 0x0080},
      {0x0240, 0x0004}, {0x1004, 0x0040},
    };
    const int pick = rng.below(6);
    b0 = kMin[pick][0];
    b1 = kMin[pick][1];
  } else {
    switch (plan.phraseMode) {
      case PM::Cantabile: {
        const int pick = rng.below(10);
        b0 = kRhyCantabile[pick][0];
        b1 = kRhyCantabile[pick][1];
        break;
      }
      case PM::Syncopated: {
        const int pick = rng.below(10);
        b0 = kRhySyncopated[pick][0];
        b1 = kRhySyncopated[pick][1];
        break;
      }
      case PM::ArpOstinato: {
        const Tone leadTone = plan.voiceTone[plan.leadRole - 1];
        const bool fastTone = (leadTone == T::Pluck || leadTone == T::Acid || leadTone == T::TranceLead ||
                               leadTone == T::Bright || leadTone == T::Reed || leadTone == T::Bell ||
                               leadTone == T::Glass);
        if (fastTone) {
          const int pick = rng.below(10);
          b0 = kRhyArp[pick][0];
          b1 = kRhyArp[pick][1];
        } else {
          const int pick = rng.below(10);
          b0 = kRhySyncopated[pick][0];
          b1 = kRhySyncopated[pick][1];
        }
        break;
      }
      case PM::CallAndRest: {
        const int pick = rng.below(8);
        b0 = kRhyCallRest[pick][0];
        b1 = kRhyCallRest[pick][1];
        break;
      }
      case PM::ChordStab: {
        const int pick = rng.below(10);
        b0 = kRhyStab[pick][0];
        b1 = kRhyStab[pick][1];
        break;
      }
    }
  }
  if (!b0) b0 = 0x0001;

  // Bar 2 ALWAYS recalls Bar 0 for instant hook recognizability (A-B-A-C / A-A'-A-B)!
  plan.leadMask[0] = b0;
  plan.leadMask[1] = b1;
  plan.leadMask[2] = b0;
  switch (plan.formPattern % 4) {
    case 0:  // A - B - A - B' (clean turnaround lift on beat 14)
      plan.leadMask[3] = b1 ? uint16_t(b1 | 0x4000u) : uint16_t(b0 & 0x0fffu);
      break;
    case 1:  // A - B - A - resolve (slightly sparser resolution bar)
      plan.leadMask[3] = b1 ? uint16_t(b1 & 0x1fffu) : 0x0101;
      break;
    case 2:  // A - B - A - B (classic 2-bar loop)
      plan.leadMask[3] = b1 ? b1 : b0;
      break;
    default: // Call-Rest: bars 0 & 2 call, bars 1 & 3 open for T4 reply
      plan.leadMask[3] = b1;
      break;
  }

  // 2) Answer / Counterpoint Rhythm (T4) — tasteful musical replies strictly in T3's gaps!
  static constexpr uint16_t kReplyCells[] = {
    0x4400,  // beats 10, 14 (classic bar-end echo)
    0x1400,  // beats 10, 12
    0x4100,  // beats 8, 14
    0x1100,  // beats 8, 12
    0x4440,  // beats 6, 10, 14 (offbeat response)
    0x0440,  // beats 6, 10
    0x2400,  // beats 10, 13
    0x4040,  // beats 6, 14
  };
  const int rCell0 = rng.below(8);
  const int rCell1 = rng.below(8);
  for (int b = 0; b < 4; ++b) {
    const uint16_t lm = plan.leadMask[b];
    const uint16_t busy = uint16_t(lm | (lm << 1));
    uint16_t cand = 0;
    if (plan.phraseMode == PM::CallAndRest || plan.formPattern == 3) {
      cand = (b & 1) ? kRhyStab[rCell1 % 10][0] : kReplyCells[rCell0];
    } else if (plan.phraseMode == PM::Cantabile) {
      cand = (b & 1) ? kReplyCells[rCell1] : kReplyCells[rCell0];
    } else if (plan.phraseMode == PM::ArpOstinato) {
      cand = (b & 1) ? 0x1100 : 0x0100;
    } else {
      cand = (b & 1) ? kReplyCells[rCell1] : uint16_t(kReplyCells[rCell0] & 0xf000u);
    }
    uint16_t clean = uint16_t(cand & ~busy);
    if (!clean) clean = uint16_t(cand & ~lm);
    if (!clean && (b & 1)) clean = uint16_t(0x4440u & ~lm);
    if (!clean && (b & 1)) clean = uint16_t(0x8888u & ~lm);
    plan.answerMask[b] = clean;
  }

  // 3) Aux Roles (T5 & T6) — harmonic glue & restrained chord-tone sparkle (never fighting T3!)
  for (int k = 0; k < 2; ++k) {
    const int role = 4 + k;
    const Tone tone = plan.voiceTone[role - 1];
    const bool bed = isBed(tone);
    const int mode = (plan.auxMode + k * 2) % 4;

    for (int b = 0; b < 4; ++b) {
      if (style.style == S::LiquidDnb && role == 5) {
        plan.auxMask[k][b] = (b % 2 == 0) ? 0x0001 : 0x0000;
      } else if (bed) {
        if (plan.slowHarmony && (b & 1)) plan.auxMask[k][b] = 0;
        else if (mode == 0) plan.auxMask[k][b] = 0x0001;                      // bar downbeat swell
        else if (mode == 1) plan.auxMask[k][b] = (b & 1) ? 0x0000 : 0x0001;   // 2-bar lush pad
        else if (mode == 2) plan.auxMask[k][b] = (b & 1) ? 0x0010 : 0x0001;   // gentle delayed entry
        else plan.auxMask[k][b] = 0x0101;                                     // half-bar breathing pad
      } else {
        // Non-bed aux (Bell / Glass / Pluck / Stab / Reed / Chirp): sparse, clean punctuation!
        if (mode == 0) {
          plan.auxMask[k][b] = (b & 1) ? 0x4000 : 0x0040;          // airy offbeat chime
        } else if (mode == 1) {
          plan.auxMask[k][b] = (b & 1) ? 0x4400 : 0x0000;          // bar 1 & 3 turnaround shimmer
        } else if (mode == 2) {
          plan.auxMask[k][b] = (b % 2 == 0) ? 0x0100 : 0x4000;     // beat 3 + bar-end sparkle
        } else {
          plan.auxMask[k][b] = (b == 1 || b == 3) ? 0x1040 : 0x0004;
        }
        if (b == 0 && !plan.auxMask[k][0] && !plan.auxMask[k][1]) plan.auxMask[k][0] = 0x0400;
      }
    }
  }
}

// -----------------------------------------------------------------------------
// 4. 6-Lane Procedural Drum Writer (5 Distinct Groove Archetypes per Family!)
// -----------------------------------------------------------------------------
constexpr uint16_t kHatClub[][2] = {
  {0x4444, 0x4444},  // classic offbeat
  {0x5555, 0x5555},  // driving 8ths
  {0xffff, 0xfeff},  // rolling 16ths
  {0x6666, 0x646e},  // syncopated 16th shuffle
  {0x4044, 0x0444},  // minimal dubby air
  {0x7777, 0x7577},  // energetic pump
  {0x4c44, 0x444c},  // swung pockets
  {0x5555, 0x5d55},  // 8th + pickup
};
constexpr uint16_t kHatDnb[][2] = {
  {0x5555, 0x5555},  // clean 8th stepper
  {0xffff, 0xfdff},  // fast rolling 16th shaker
  {0x7777, 0x7577},  // classic breakbeat shuffle
  {0x4444, 0x4c44},  // sparse deep liquid air
  {0x6666, 0x6e66},  // skippy roll
  {0x5755, 0x5575},  // swung break
  {0x55d5, 0x5555},  // turnaround hat lift
  {0x4545, 0x5545},  // minimal neuro
};
constexpr uint16_t kHatGarage[][2] = {
  {0x4c4c, 0x444c}, {0x4e44, 0x6484}, {0x48cc, 0x4c46}, {0x4244, 0x2484},
  {0x0444, 0x4c04}, {0x6c44, 0x4486},
};
constexpr uint16_t kHatDub[][2] = {
  {0x0444, 0x4444}, {0x4404, 0x4044}, {0x0404, 0x4044}, {0x5555, 0x4545},
  {0x4444, 0x4404}, {0x0440, 0x4404},
};

constexpr uint16_t kOpenHatClub[][2] = {
  {0x4444, 0x4444},  // classic offbeat OH
  {0x0404, 0x0404},  // half-speed OH
  {0x0040, 0x4000},  // sparse accent OH
  {0x5555, 0x5555},  // relentless 8th ride/OH
  {0x0000, 0x4000},  // minimal bar-2 lift
  {0x4040, 0x4044},  // alternating club lift
};
constexpr uint16_t kOpenHatBreak[][2] = {
  {0x0004, 0x0404}, {0x4000, 0x0400}, {0x5555, 0x5555}, {0x0040, 0x0040},
  {0x1111, 0x1111}, {0x0000, 0x4004},
};
constexpr uint16_t kPercGroove[][2] = {
  {0x0820, 0x2080}, {0x0080, 0x2008}, {0x0220, 0x8020}, {0x2000, 0x0808},
  {0x0800, 0x8002}, {0x0208, 0x0820},
};
constexpr uint16_t kHardgrooveTomL[][2] = {
  {0x0280, 0x0280}, {0x0082, 0x0280}, {0x0208, 0x0802}, {0x2080, 0x0280},
};
constexpr uint16_t kHardgrooveTomH[][2] = {
  {0x2008, 0x8020}, {0x0820, 0x2008}, {0x8020, 0x2080}, {0x0800, 0x8208},
};
constexpr uint16_t kGhostDnb[][2] = {
  {0x0280, 0x8280}, {0x0200, 0x8080}, {0x8280, 0x0280}, {0x0280, 0x4280},
  {0x0080, 0x8200}, {0x0000, 0x8280},
};
constexpr uint16_t kGhostGarage[][2] = {
  {0x0808, 0x4080}, {0x0080, 0x0880}, {0x0880, 0x0088}, {0x4080, 0x0800},
};

void writeDrums(DicePat& pattern, const Score& style, const DiceOpts& opts, Section section,
                const Composition& plan, Rng& random) {
  const auto& prof = styleProfile(style.style);
  const auto gs = prof.groove;
  const bool ambient = gs == GS::AmbientSparse;
  const bool clicks = gs == GS::ClicksCuts;
  const int bars = std::max(1, pattern.length / 16);
  const int dm = plan.drumMode % 5;

  for (int at = 0; at < pattern.length; ++at) {
    const int bar = at / 16;
    const int beat = at % 16;
    const int bIdx = bar & 3;
    const int half = bar & 1;
    const bool finalBar = (bar == bars - 1);
    const uint16_t mbit = uint16_t(1u << beat);

    uint16_t kMask = plan.kickMask[bIdx];
    uint16_t sMask = style.bars[half].snare;
    uint16_t chMask = style.bars[half].hats;
    uint16_t ohMask = 0;
    uint16_t pMask = style.bars[half].perc;
    uint16_t gMask = 0;

    if (plan.variety) {
      switch (gs) {
        case GS::FourFloor:
          if (dm == 0) {  // Classic Club 4/4
            sMask = 0x1010;
            chMask = kHatClub[0][half];
            ohMask = kOpenHatClub[0][half];
            pMask = kPercGroove[plan.percVar % 6][half];
            gMask = 0;
          } else if (dm == 1) {  // Driving 16th Roller
            sMask = (half ? 0x1010 : 0x1000);
            chMask = kHatClub[2][half];
            ohMask = kOpenHatClub[1][half];
            pMask = euclid16(5, (plan.percVar + half * 2) % 8);
            gMask = uint16_t(half ? 0x8000 : 0x0080);
          } else if (dm == 2) {  // Tribal / Ride Groove
            sMask = (style.style == S::WarehouseTechno || style.style == S::AcidTechno) ? 0x1000 : 0x1010;
            chMask = kHatClub[1][half];
            ohMask = kOpenHatClub[3][half];
            pMask = kHardgrooveTomL[plan.percVar % 4][half];
            gMask = kHardgrooveTomH[plan.ghostVar % 4][half];
          } else if (dm == 3) {  // Minimal Spacious Club
            sMask = (half ? 0x1000 : 0x0000);
            chMask = kHatClub[4][half];
            ohMask = kOpenHatClub[2][half];
            pMask = euclid16(3, 3 + (plan.percVar % 5));
            gMask = 0;
          } else {  // Syncopated Club Shuffle
            sMask = 0x1010;
            chMask = kHatClub[3 + (plan.hatVar % 5)][half];
            ohMask = kOpenHatClub[5][half];
            pMask = kPercGroove[plan.percVar % 6][half];
            gMask = uint16_t(half ? 0x8200 : 0x0280);
          }
          break;

        case GS::PsyKbbb:
          sMask = (style.style == S::FullOn) ? 0x1010 : ((style.style == S::Goa && (dm & 1)) ? 0x1000 : 0x0000);
          chMask = kHatClub[(dm + plan.hatVar) % 6][half];
          ohMask = (dm == 0) ? 0x4444 : (dm == 1 ? 0x0404 : (half ? 0x4440 : 0x0040));
          pMask = (dm >= 2) ? euclid16(3 + (dm % 3), 2 + (plan.percVar % 5)) : kPercGroove[plan.percVar % 6][half];
          gMask = (dm == 1 || opts.density == DiceDensity::Busy) ? uint16_t(0x2222) : 0;
          break;

        case GS::DubMinimal:
          sMask = (style.style == S::DubTechno) ? 0x0000 : ((dm >= 2) ? 0x1000 : 0x0000);
          chMask = kHatDub[(dm + plan.hatVar) % 6][half];
          ohMask = (dm == 0) ? (half ? 0x4000 : 0x0000) : (dm == 1 ? 0x0404 : (half ? 0x4040 : 0x0040));
          pMask = euclid16(2 + (dm % 2), 3 + (plan.percVar % 6));
          gMask = 0;
          break;

        case GS::Hardgroove:
          sMask = (dm == 3) ? 0x1000 : 0x1010;
          chMask = kHatClub[(dm + plan.hatVar) % 8][half];
          ohMask = kOpenHatClub[dm % 4][half];
          pMask = (dm < 3) ? kHardgrooveTomL[plan.percVar % 4][half] : euclid16(5, 1 + (plan.percVar % 4));
          gMask = (dm < 3) ? kHardgrooveTomH[plan.ghostVar % 4][half] : euclid16(3, 5 + (plan.ghostVar % 4));
          break;

        case GS::DnBRolling:
        case GS::DnBLiquid:
        case GS::DnBNeuro:
          sMask = 0x1010;  // Sacred DnB backbeat on beats 2 & 4
          if (dm == 0) {  // Classic 2-Step
            chMask = kHatDnb[0][half];
            ohMask = kOpenHatBreak[0][half];
            pMask = kPercGroove[plan.percVar % 6][half];
            gMask = kGhostDnb[0][half];
          } else if (dm == 1) {  // Rolling 16th Stepper + Ride
            chMask = kHatDnb[1][half];
            ohMask = kOpenHatBreak[2][half];
            pMask = uint16_t(half ? 0x8000 : 0x0020);
            gMask = kGhostDnb[2][half];
          } else if (dm == 2) {  // Breakbeat Shuffle
            chMask = kHatDnb[2][half];
            ohMask = kOpenHatBreak[4][half];
            pMask = euclid16(3, 2 + (plan.percVar % 4));
            gMask = kGhostDnb[3][half];
          } else if (dm == 3) {  // Sparse Deep Liquid/Minimal
            chMask = kHatDnb[3][half];
            ohMask = kOpenHatBreak[5][half];
            pMask = (half ? 0x0800 : 0x0000);
            gMask = kGhostDnb[5][half];
          } else {  // Heavy Chopped Neuro/Roller
            chMask = kHatDnb[4 + (plan.hatVar % 4)][half];
            ohMask = kOpenHatBreak[1][half];
            pMask = kPercGroove[plan.percVar % 6][half];
            gMask = kGhostDnb[plan.ghostVar % 6][half];
          }
          break;

        case GS::JungleBreak:
          sMask = (half && (dm & 1)) ? 0x1410 : 0x1010;
          if (bar == 3 && (dm >= 2)) sMask = 0x9410;
          chMask = kHatDnb[(dm + plan.hatVar) % 8][half];
          ohMask = kOpenHatBreak[(dm + plan.openHatVar) % 6][half];
          pMask = euclid16(3 + (dm % 3), 1 + (plan.percVar % 5));
          gMask = kGhostDnb[(dm + plan.ghostVar + half) % 6][half];
          break;

        case GS::Halftime:
          sMask = 0x0100;  // Heavy beat 3 snare
          chMask = kHatDnb[(dm + plan.hatVar) % 8][half];
          ohMask = (dm & 1) ? 0x4040 : (half ? 0x4000 : 0x0040);
          pMask = euclid16(2 + (dm % 3), 2 + (plan.percVar % 6));
          gMask = (dm >= 2) ? uint16_t(half ? 0x4020 : 0x0020) : uint16_t(0x8000);
          break;

        case GS::Garage2Step:
          sMask = 0x1010;
          chMask = kHatGarage[(dm + plan.hatVar) % 6][half];
          ohMask = (dm == 0) ? 0x0404 : (dm == 1 ? (half ? 0x4000 : 0x0040) : 0x0040);
          pMask = uint16_t(euclid16(3 + (dm % 2), 3 + (plan.percVar % 5)) & ~0x1010u);
          gMask = kGhostGarage[(dm + plan.ghostVar) % 4][half];
          break;

        case GS::SpeedGarage:
          sMask = 0x1010;
          chMask = kHatGarage[(dm + plan.hatVar) % 6][half];
          ohMask = kOpenHatClub[dm % 4][half];
          pMask = uint16_t(euclid16(3 + (dm % 3), 2 + (plan.percVar % 5)) & ~0x1010u);
          gMask = kGhostGarage[(dm + plan.ghostVar) % 4][half];
          break;

        case GS::GabberHard:
          sMask = (dm & 1) ? 0x1010 : uint16_t(half ? 0x1010 : 0x1000);
          chMask = kHatClub[(dm + plan.hatVar) % 6][half];
          ohMask = kOpenHatClub[(dm + plan.openHatVar) % 4][half];
          pMask = (dm == 0) ? uint16_t(half ? 0x8000 : 0x0000) : euclid16(2 + (dm % 3), 2 + (plan.percVar % 5));
          gMask = (dm >= 2) ? uint16_t(half ? 0x4000 : 0x0000) : 0;
          break;

        case GS::Industrial:
          sMask = (style.pulse == P::Straight) ? uint16_t(half ? 0x1010 : 0x1000) : 0x1010;
          chMask = kHatClub[(dm + plan.hatVar) % 6][half];
          ohMask = kOpenHatClub[(dm + plan.openHatVar) % 6][half];
          pMask = euclid16(3 + (dm % 4), 1 + (plan.percVar % 6));
          gMask = (dm & 1) ? uint16_t(half ? 0x2080 : 0x0800) : 0;
          break;

        case GS::DarkwaveBeat:
          sMask = 0x1010;
          chMask = (dm == 0) ? 0x5555 : (dm == 1 ? 0x4444 : (dm == 2 ? 0xffff : 0x4555));
          ohMask = half ? 0x4000 : 0x0400;
          pMask = (dm >= 2) ? uint16_t(half ? 0x0008 : 0x0020) : 0;
          gMask = 0;
          break;

        case GS::IdmBroken:
          sMask = (dm & 1) ? uint16_t(half ? 0x2020 : 0x0140) : uint16_t(half ? 0x1250 : 0x1490);
          chMask = euclid16(5 + (dm * 2) % 7, (plan.hatVar + half * 3) % 8);
          ohMask = half ? 0x4000 : 0x0040;
          pMask = euclid16(3 + (dm % 3), (plan.percVar + half * 5) % 8);
          gMask = kGhostDnb[(dm + plan.ghostVar) % 6][half];
          break;

        case GS::Polyrhythm:
          sMask = (dm & 1) ? 0x0100 : 0x1010;
          chMask = (at % (3 + (dm % 2)) == 0) ? mbit : 0;
          ohMask = (at % 5 == 0) ? mbit : 0;
          pMask = (at % 7 == 0) ? mbit : 0;
          gMask = 0;
          break;

        case GS::ClicksCuts:
          sMask = 0;
          chMask = euclid16(2 + (dm % 3), (plan.hatVar + half * 5) % 11);
          ohMask = euclid16(2 + ((dm + 1) % 3), (plan.openHatVar + half * 3) % 11);
          pMask = euclid16(1 + (dm % 2), (plan.percVar + half * 7) % 13);
          gMask = (dm & 1) ? uint16_t(half ? 0x0800 : 0x0004) : 0;
          break;

        case GS::AmbientSparse:
          sMask = 0;
          chMask = 0;
          ohMask = (style.style == S::BerlinSchool && (bar & 1) == 0) ? 0x4000 : 0;
          pMask = (style.style != S::GenerativeAmbient && finalBar && beat == 8) ? mbit : 0;
          gMask = 0;
          break;
      }
    } else {
      ohMask = style.bars[half].perc;
      pMask = 0;
    }

    int mask = 0;
    if (kMask & mbit) mask |= 1;
    if (sMask & mbit) mask |= 2;
    if (chMask & mbit) mask |= 4;
    if (ohMask & mbit) mask |= 8;
    if (pMask & mbit) mask |= 16;
    if (gMask & mbit) mask |= 32;
    if ((mask & 12) == 12) mask &= ~4;

    if (opts.density == DiceDensity::Sparse) {
      // Noticeably stripped-back, spacious drum groove (keeps core kick/snare anchors)
      if (!finalBar || beat < 12) mask &= ~(16 | 32);
      if (beat % 8 != 2) mask &= ~8;
      if (beat % 2 == 1) mask &= ~4;
      if ((gs == GS::FourFloor || gs == GS::PsyKbbb || gs == GS::DubMinimal ||
           gs == GS::Hardgroove || gs == GS::SpeedGarage || gs == GS::GabberHard ||
           gs == GS::DarkwaveBeat) && beat % 4 != 2) {
        mask &= ~4;
      }
      if (beat % 2 == 1) mask &= ~1;
    } else if (opts.density == DiceDensity::Busy) {
      if (ambient) {
        if ((bar & 1) && (beat == 6 || beat == 14)) mask |= 16;
      } else if (!clicks) {
        // Energetic, dense percussion: 16th hats, offbeat opens, euclidean perc & ghosts
        if (!(mask & 8)) {
          if (gs == GS::DnBRolling || gs == GS::DnBLiquid || gs == GS::DnBNeuro ||
              gs == GS::JungleBreak || gs == GS::PsyKbbb || gs == GS::IdmBroken ||
              gs == GS::GabberHard || gs == GS::Industrial) {
            mask |= 4;
          } else if (beat % 2 == 0 || beat % 4 == 3) {
            mask |= 4;
          }
        }
        if ((beat == 2 || beat == 6 || beat == 10 || beat == 14) && !(mask & 2)) {
          mask |= 8;
          mask &= ~4;
        }
        const uint16_t busyPerc = euclid16(5 + (bar & 1) * 2, 2 + (plan.percVar % 4));
        if ((busyPerc & mbit) && !(mask & 3)) mask |= 16;
        if ((beat == 7 || beat == 9 || beat == 13 || beat == 15) && !(mask & 3)) {
          if (gs != GS::FourFloor || beat == 7 || beat == 15) mask |= 32;
        }
      } else {
        if (beat % 4 == 2 && (bar & 1)) mask |= 16;
      }
    }

    uint8_t ratchet = 0;
    uint8_t prob = 100;
    int velBoost = 0;

    if (section == Section::Intro && !ambient) {
      if (bars >= 4 && bar < 2) {
        mask &= ~(8 | 32);
        if (gs == GS::FourFloor || gs == GS::PsyKbbb || gs == GS::GabberHard) mask &= ~2;
      }
      if (finalBar && beat >= 12 && (beat == 12 || beat == 14)) mask |= 2;
    } else if (section == Section::Break) {
      mask &= ~(1 | 2 | 32);
      if (beat % 4 != 2) mask &= ~8;
    } else if (section == Section::Outro) {
      if (bars >= 4 && bar >= 2) mask &= ~(1 | 8 | 32);
      else mask &= ~(8 | 16);
    } else if (section == Section::Build && !ambient) {
      // 6 genre-aware BUILD archetypes (always kick-free so DROP hits hard!)
      static constexpr uint8_t kBuildTechno[4] = {1, 2, 4, 5};
      static constexpr uint8_t kBuildBreak[4]  = {3, 4, 2, 5};
      static constexpr uint8_t kBuildClub[4]   = {0, 2, 4, 1};
      static constexpr uint8_t kBuildPsyInd[4] = {2, 4, 0, 1};
      static constexpr uint8_t kBuildWave[4]   = {5, 1, 2, 3};
      const uint8_t* bPool = kBuildClub;
      if (gs == GS::DubMinimal || gs == GS::Hardgroove || style.style == S::WarehouseTechno ||
          style.style == S::HypnoticTechno || style.style == S::MinimalTechno) {
        bPool = kBuildTechno;
      } else if (gs == GS::DnBRolling || gs == GS::DnBLiquid || gs == GS::DnBNeuro ||
                 gs == GS::JungleBreak || gs == GS::Halftime || gs == GS::Garage2Step ||
                 gs == GS::IdmBroken || gs == GS::Polyrhythm || gs == GS::ClicksCuts) {
        bPool = kBuildBreak;
      } else if (gs == GS::PsyKbbb || gs == GS::Industrial) {
        bPool = kBuildPsyInd;
      } else if (gs == GS::DarkwaveBeat) {
        bPool = kBuildWave;
      }
      const int bMode = bPool[(plan.fillVar + plan.archetype + plan.drumMode) & 3];
      const int relBar = bars >= 4 ? bar : (bar + 2);
      const bool sparseB = (opts.density == DiceDensity::Sparse);
      const bool busyB = (opts.density == DiceDensity::Busy);
      const int origMask = mask & ~1;
      mask = 0;

      switch (bMode) {
        case 0:  // Classic accelerating snare roll + drop-out breath
          if (relBar == 0) mask = (beat % 4 == 0) ? (2 | 4) : (origMask & 4);
          else if (relBar == 1) { mask = (beat % 2 == 0) ? (2 | 4) : (busyB ? 4 : 0); velBoost = -8 + beat; }
          else if (relBar == 2) { mask = (sparseB && (beat & 1)) ? 0 : (2 | ((beat % 2 == 0) ? 4 : 0)); velBoost = -12 + beat; }
          else {
            if (beat < 8) {
              mask = (sparseB && (beat & 1)) ? 0 : 2;
              if (!sparseB && beat >= 4) ratchet = (beat >= 6) ? 3 : 2;
              velBoost = beat * 2;
            } else if (beat == ((plan.snareVar & 1) ? 14 : 12)) mask = 16;
          }
          break;

        case 1:  // Hypnotic offbeat hat + Euclidean clap/perc tension (no EDM snare roll)
          if (relBar == 0) {
            mask = (beat % 4 == 2) ? 8 : (origMask & 4);
            velBoost = -6;
          } else if (relBar == 1) {
            mask = (beat % 4 == 2) ? 8 : ((sparseB && (beat & 1)) ? 0 : 4);
            if (beat == 12 || (busyB && beat == 4)) mask |= 16;
            velBoost = -6 + beat / 2;
          } else if (relBar == 2) {
            mask = (beat % 2 == 0) ? 4 : 0;
            if (euclid16(busyB ? 7 : 5, 2) & mbit) mask |= 16;
            if (beat == 4 || beat == 12) mask |= 2;
            velBoost = -4 + beat / 2;
          } else {
            if (beat < 8) {
              mask = (beat % 2 == 0) ? 4 : (busyB ? 32 : 0);
              if (beat == 2 || beat == 6) mask |= 8;
            } else if (beat == 12) mask = 2 | 16;
            else if (beat == 14) mask = (plan.snareVar & 1) ? 8 : 2;
            else if (busyB && beat == 15) mask = 32;
            velBoost = beat;
          }
          break;

        case 2:  // Tribal rolling tom / perc cascade buildup
          if (relBar == 0) {
            if (euclid16(sparseB ? 3 : 5, 0) & mbit) mask |= 16;
            if (beat % 4 == 2) mask |= 4;
          } else if (relBar == 1) {
            if (euclid16(sparseB ? 5 : 7, 1) & mbit) mask |= 16;
            if (euclid16(4, 2) & mbit) mask |= 32;
            velBoost = -6 + beat / 2;
          } else if (relBar == 2) {
            if (beat % 2 == 0 || busyB) mask |= (beat % 4 == 2) ? 32 : 16;
            if (beat % 4 == 2) mask |= 8;
            velBoost = -8 + beat;
          } else {
            if (beat == 0 || beat == 3 || beat == 6 || beat == 8 || beat == 10) mask = (beat % 2 == 0) ? 16 : 32;
            else if (beat == 12) { mask = 2 | 16; if (busyB) ratchet = 2; }
            else if (beat == 13 && !sparseB) mask = 32;
            velBoost = -2 + beat;
          }
          break;

        case 3:  // Chopped breakbeat / ghost-snare tension roll
          if (relBar == 0) {
            mask = origMask & (2 | 4 | 8 | 32);
          } else if (relBar == 1) {
            mask = origMask & (2 | 4 | 8 | 32);
            if (beat == 7 || beat == 15) mask |= 32;
            velBoost = -4 + beat / 2;
          } else if (relBar == 2) {
            mask = (beat % 2 == 0) ? 4 : 0;
            if (beat == 2 || beat == 4 || beat == 7 || beat == 10 || beat == 12 || beat == 15)
              mask |= (beat == 4 || beat == 12) ? 2 : 32;
            velBoost = -6 + beat;
          } else {
            if (beat == 0 || beat == 2 || beat == 4 || beat == 6 || beat == 8 || beat == 10) {
              mask = (beat == 0 || beat == 4 || beat == 8) ? 2 : 32;
              if (!sparseB && (beat == 6 || beat == 10)) ratchet = 2;
            } else if (beat == 11) mask = 16;
            else if (beat == 12 && !sparseB) mask = 2;
            velBoost = beat;
          }
          break;

        case 4:  // Polyrhythmic 3-over-4 tension crescendo + full silence drop-out
          if (relBar == 0) {
            if (beat % 3 == 0) mask = 16;
            else if (beat % 4 == 2) mask = 4;
          } else if (relBar == 1) {
            if (beat % 3 == 0) mask = 16 | 4;
            else if (beat % 3 == 2 && !sparseB) mask = 32;
            velBoost = -6 + beat / 2;
          } else if (relBar == 2) {
            if (beat % 3 == 0) mask = 2;
            else if (beat % 3 == 2) mask = 16;
            else if (busyB) mask = 4;
            velBoost = -8 + beat;
          } else {
            if (beat == 0 || beat == 3 || beat == 6 || beat == 8 || beat == 10 || beat == 11) {
              mask = (beat >= 8) ? 2 : 16;
              if (beat == 11 && !sparseB) ratchet = 2;
            }
            velBoost = beat;
          }
          break;

        default:  // Case 5: Minimalist spacious breath + crisp 2-hit pickup
          if (relBar == 0) {
            mask = (beat % 8 == 2) ? 8 : (origMask & 16);
            velBoost = -8;
          } else if (relBar == 1) {
            mask = (beat % 4 == 2) ? 4 : (origMask & 16);
            if (beat == 12) mask |= 32;
          } else if (relBar == 2) {
            mask = (beat == 4 || beat == 12) ? 2 : ((beat % 4 == 2) ? 8 : (busyB ? 4 : 0));
            velBoost = -4 + beat / 2;
          } else {
            if (beat < 8) mask = (beat % 4 == 2) ? 4 : 0;
            else if (beat == 12) mask = 16;
            else if (beat == 14) mask = 2;
            else if (beat == 15 && !sparseB) mask = 32;
            velBoost = beat;
          }
          break;
      }
      mask &= ~1;  // guarantee zero kick in BUILD so DROP hits with maximum impact
    } else if (isPeak(section) && !ambient && !clicks) {
      if (section == Section::Drop && (beat == 2 || beat == 6 || beat == 10 || beat == 14) &&
          (gs == GS::FourFloor || gs == GS::DnBRolling || gs == GS::JungleBreak)) {
        mask |= 8;
        mask &= ~4;
      }
      if (isAnswer(section) && style.style == S::DarkPsy && at >= pattern.length - 8) {
        mask &= ~(1 | 2);
        if (beat == 12 || beat == 14) mask |= 16;
      } else if (finalBar && pattern.length >= 32 && (isAnswer(section) || (section == Section::Main && beat >= 14))) {
        const int fill = isAnswer(section) ? ((plan.fillVar + plan.drumMode) % 6) : 0;
        if (section == Section::Main) {
          if (beat == 14 && (plan.fillVar & 1)) mask |= 16;
          if (beat == 15) mask |= 32;
        } else if (fill == 0 && beat >= 12) {
          mask &= ~1;
          if (beat == 12) mask |= 2;
          if (beat == 14) { mask |= 2; if (gs == GS::JungleBreak || gs == GS::DnBNeuro || gs == GS::DnBRolling) ratchet = 2; }
          if (beat == 15) mask |= 16;
        } else if (fill == 1 && beat >= 10) {
          mask &= ~(1 | 4 | 8);
          if (beat == 10 || beat == 12 || beat == 14 || beat == 15) mask |= (beat < 14 ? 16 : 2);
          if (beat == 15) ratchet = 2;
        } else if (fill == 2 && beat >= 8) {
          mask &= ~(1 | 4);
          if (beat == 12) mask |= 2;
          if (beat == 14) mask |= 8;
        } else if (fill == 3 && beat >= 12) {
          mask &= ~1;
          if (beat == 12 || beat == 13 || beat == 15) mask |= (beat == 13 ? 32 : 2);
        } else if (fill == 4 && beat >= 10) {
          // Polyrhythmic 3-step perc/tom turnaround
          mask &= ~(1 | 4 | 8);
          if (beat == 10 || beat == 13) mask |= 16;
          if (beat == 15) mask |= 32;
        } else if (fill == 5 && beat >= 12) {
          // Dramatic full-bar-end drop-out + lone open-hat pickup
          mask = (beat == 14) ? 8 : (beat == 15 ? 32 : 0);
        }
      }
    }

    if (isPeak(section) && !ratchet && plan.variety >= 30) {
      if ((gs == GS::JungleBreak || gs == GS::IdmBroken) && (mask & 2) && finalBar && beat == 12) ratchet = 2;
      if (gs == GS::IdmBroken && (mask & 32) && beat == 14 && random.below(2) == 0) ratchet = 3;
    }
    if ((mask == 32 || mask == 16) && beat % 4 != 0 && !finalBar && plan.variety >= 25 && random.below(3) == 0)
      prob = 78;
    if (style.accent == A::None && !plan.variety) mask &= ~8;
    if (!mask) continue;

    int vel = 86;
    int accent = 0;
    if (mask & 1) { vel = (beat % 4 == 0) ? 114 : 104; if (mask & ~3) accent |= (mask & 3); }
    else if (mask & 2) { vel = 109; if (mask & ~3) accent |= 2; }
    else if (mask & 8) vel = 90 + int(random.below(11)) - 5;
    else if (mask & 4) vel = (beat % 4 == 2 ? 92 : 76) + int(random.below(11)) - 5;
    else if (mask & 16) vel = 84 + int(random.below(13)) - 6;
    else if (mask & 32) vel = 66 + int(random.below(13)) - 6;
    vel = clampi(vel + velBoost, 24, 127);

    auto& st = pattern.steps[0][at];
    st.note = static_cast<uint8_t>(vel);
    setLaneMask(st, static_cast<uint16_t>(mask));
    if (accent) putFx(st, Fx::ACC, static_cast<uint8_t>(accent));
    if (ratchet >= 2) putFx(st, Fx::RAT, static_cast<uint8_t>((kRatUp << 4) | ratchet));
    if (prob < 100) putFx(st, Fx::PRB, prob);
    if (!(mask & 3) && (mask & (16 | 32)) && opts.groove >= 25 && beat % 2 == 1) {
      putFx(st, Fx::NDG, static_cast<uint8_t>(clampi(int(opts.groove) / 14, 1, 7)));
    }
  }
}

// -----------------------------------------------------------------------------
// 5. Dub Techno 3-Voice Stereo Generator
// -----------------------------------------------------------------------------
struct DubChordEvt { uint8_t step; int8_t pitches[3]; uint16_t gate; uint8_t echo; };
struct DubBassEvt { uint8_t step; int8_t pitch; uint16_t gate; };
struct DubTake { uint8_t chords; DubChordEvt chord[3]; DubBassEvt bass[4]; uint8_t padStep; int8_t padPitch; };

constexpr DubTake dubTakes[] = {
  {2, {{6, {15, 22, 26}, 165, 0}, {26, {15, 21, 24}, 260, 96}},
   {{0, 0, 310}, {12, 0, 104}, {18, -7, 450}, {30, 0, 165}}, 2, 31},
  {2, {{2, {15, 19, 22}, 315, 0}, {20, {15, 19, 24}, 395, 78}},
   {{0, 0, 480}, {9, 0, 210}, {18, -4, 540}, {29, -4, 110}}, 5, 34},
  {3, {{5, {19, 22, 26}, 140, 0}, {12, {17, 22, 26}, 115, 0}, {25, {17, 20, 24}, 185, 100}},
   {{0, 0, 240}, {11, -2, 220}, {22, -7, 420}, {30, 0, 110}}, 13, 29},
  {3, {{0, {15, 19, 24}, 420, 0}, {15, {14, 17, 22}, 240, 0}, {28, {12, 15, 20}, 250, 88}},
   {{0, 0, 520}, {13, -2, 420}, {26, -4, 280}, {31, -4, 110}}, 18, 24},
  {2, {{10, {15, 22, 26}, 185, 0}, {22, {17, 21, 24}, 235, 94}},
   {{0, 0, 360}, {14, 0, 130}, {20, -7, 410}, {28, -2, 180}}, 0, 31},
  {3, {{3, {15, 19, 22}, 130, 0}, {6, {15, 19, 26}, 170, 0}, {24, {14, 17, 22}, 220, 96}},
   {{0, 0, 280}, {10, 0, 160}, {16, -2, 480}, {30, 0, 140}}, 4, 29},
};

int popcount16(uint16_t mask) {
  int n = 0;
  for (uint16_t m = mask; m; m &= static_cast<uint16_t>(m - 1)) ++n;
  return n;
}

uint16_t thinMask(uint16_t mask, bool keepDownbeat) {
  if (!mask) return 0;
  uint16_t out = 0;
  int kept = 0;
  int seen = 0;
  for (int i = 0; i < 16; ++i) {
    const uint16_t bit = static_cast<uint16_t>(1u << i);
    if (!(mask & bit)) continue;
    if ((i == 0 && keepDownbeat) || (seen % 2 == 0)) {
      out |= bit;
      ++kept;
    }
    ++seen;
  }
  if (!kept) {
    for (int i = 0; i < 16; ++i) {
      if (mask & (1u << i)) { out = static_cast<uint16_t>(1u << i); break; }
    }
  }
  return out;
}

void writeDub(DicePat& pattern, int role, const DiceOpts& opts, Section section, int root, const Composition& plan, Rng& random) {
  const bool peak = isPeak(section);
  const bool answer = isAnswer(section);
  const int tonic = 36 + root;
  if (section == Section::Break || section == Section::Outro) {
    if (section == Section::Break && role == 5) writeNote(pattern.steps[role][0], tonic + 31, 58, 760);
    return;
  }
  const bool compact = pattern.length == 16;
  const int takeIdx = (plan.variant == 0) ? 0 : (plan.dubProg % 6);
  const auto& dplan = dubTakes[takeIdx];
  const int stepShift = (plan.variant == 0 || !plan.variety) ? 0 : ((plan.dubRhythm % 5) - 2);

  for (int start = 0; start < pattern.length; start += 32) {
    const int phraseIdx = start / 32;
    const bool echo = (start % 64 == 32) || (pattern.length <= 32 && answer);
    const auto strike = [&](int at, int note, int velocity, int gate, int send, int flt) {
      if (compact) { at /= 2; gate = std::max(70, gate * 3 / 4); }
      if (at < 0 || start + at >= pattern.length) return;
      auto& step = pattern.steps[role][start + at];
      writeNote(step, note, velocity + int(random.below(5)) - 2, gate);
      if (role >= 2 && role <= 4) {
        putFx(step, Fx::DLY, static_cast<uint8_t>(send));
        if (flt > 0) putFx(step, Fx::FLT, static_cast<uint8_t>(clampi(flt, 44, 108)));
      }
    };
    if (role == 1) {
      if (!peak && section != Section::Intro) continue;
      constexpr int levels[] = {94, 78, 88, 84};
      for (unsigned hit = 0; hit < 4; ++hit) {
        if (opts.density == DiceDensity::Sparse && (hit == 1 || hit == 3)) continue;
        strike(dplan.bass[hit].step, tonic + dplan.bass[hit].pitch, levels[hit], dplan.bass[hit].gate, 0, 0);
      }
      if (opts.density == DiceDensity::Busy) {
        strike(6, tonic, 82, 180, 0, 0);
        strike(24, tonic - 2, 80, 170, 0, 0);
      }
    } else if (role == 5) {
      if (opts.density == DiceDensity::Sparse && phraseIdx > 0) continue;
      strike(dplan.padStep, tonic + dplan.padPitch, 60, takeIdx == 2 ? 390 : 720, 0, 0);
      if (answer && dplan.padStep < 16) strike(21, tonic + dplan.padPitch - 2, 52, 620, 0, 0);
    } else {
      if (!peak && section != Section::Intro && section != Section::Build) continue;
      const int voice = role - 2;
      const int count = (peak || section == Section::Build) ? dplan.chords : 1;
      for (int hit = 0; hit < count; ++hit) {
        const auto& chord = dplan.chord[hit];
        const bool tail = (hit + 1 == dplan.chords);
        if (opts.density == DiceDensity::Sparse && !tail && count > 1) continue;
        const int pos = clampi(int(chord.step) + (hit == 0 ? stepShift : 0), 0, 31);
        const int inversion = (tail && answer && voice == 2 && plan.variety && (plan.variant & 1)) ? 12 : 0;
        int flt = 0;
        if (section == Section::Build) flt = 54 + phraseIdx * 16 + hit * 10;
        else if (plan.variety) flt = 60 + phraseIdx * 9 + (tail ? 12 : 0) + (answer ? 6 : 0);
        strike(pos, tonic + chord.pitches[voice] + inversion,
               (tail ? 84 : 91) - voice * 8, chord.gate, echo ? chord.echo : 0, flt);
      }
      if (opts.density == DiceDensity::Busy && peak) {
        const auto& c0 = dplan.chord[0];
        const int extraPos = (dplan.chord[0].step < 10) ? 14 : 4;
        strike(extraPos, tonic + c0.pitches[voice], 82 - voice * 8, 130, echo ? 64 : 24, 68);
        if (dplan.chords <= 2)
          strike(22, tonic + c0.pitches[voice], 78 - voice * 8, 140, echo ? 72 : 30, 74);
      }
    }
  }
}

// -----------------------------------------------------------------------------
// 6. Multi-Texture Procedural Bass Engine (5 Distinct Bass Textures per Style!)
// -----------------------------------------------------------------------------
void writeBass(DicePat& pattern, const Score& style, const DiceOpts& opts, Section section,
               int root, ScaleType scale, const Composition& plan, Rng& random) {
  const auto& prof = styleProfile(style.style);
  const auto& voice = style.voices[0];
  const bool ambient = prof.bass == BS::DronePedal;
  const int bm = plan.bassMode % 5;

  if (!isPeak(section) && !ambient) {
    if (section != Section::Intro || pattern.length < 64) return;
  }

  // Acid 303 procedural generator: 8 radically distinct TB-303 archetypes + 4 filter shapes!
  if (prof.bass == BS::Acid303 && plan.variety) {
    struct AcidPreset {
      uint16_t r0, r1;           // 16-step note masks (bar 0/2, bar 1/3)
      uint16_t accMask;          // accent bitmask
      uint16_t sldMask;          // slide bitmask
      uint16_t octMask;          // +12 octave jump bitmask
      int8_t deg[8];             // 8-note 303 pitch sequence (bar-locked!)
    };
    static constexpr AcidPreset kAcidBank[8] = {
      // 0: Classic Phuture / Chicago hypnotic sparse 3-note squelch
      {0x2449, 0x4249, 0x2040, 0x0408, 0x2000, {0, 0, 2, 0, 6, 0, 2, 0}},
      // 1: Relentless 16th Acid Techno machine (rolling off-kick pulse)
      {0xeeee, 0xeb6e, 0x4210, 0x0840, 0x4020, {0, 0, 0, 1, 0, 4, 3, 0}},
      // 2: Funky Acid House octave-bounce bassline
      {0x5249, 0x4a49, 0x4040, 0x0240, 0x4240, {0, 0, 4, 0, 2, 0, 4, 6}},
      // 3: Dark Phrygian half-step acid growler (menacing b2 tension)
      {0x1249, 0x4849, 0x0808, 0x0208, 0x0800, {0, 1, 0, 0, 4, 1, 0, 3}},
      // 4: Polymetric 3-over-16 / 5-over-16 hardware 303 sequencer
      {0x9249, 0x4924, 0x8040, 0x1040, 0x8200, {0, 4, 2, 0, 5, 4, 2, 1}},
      // 5: Half-bar sub-pocket vs screaming high-octave tail (Call & Squelch)
      {0xee09, 0xae09, 0xa800, 0x6400, 0xe800, {0, 0, 0, 2, 4, 3, 2, 0}},
      // 6: Melodic chord-following Dorian / Minor acid line
      {0x4a55, 0x5255, 0x1040, 0x0810, 0x4004, {0, 2, 4, 2, 0, 4, 5, 4}},
      // 7: Broken Acid Breaks stutter & syncopated glides
      {0x448d, 0x824d, 0x4080, 0x0484, 0x4008, {0, 0, 3, 0, 4, 2, 0, 6}},
    };

    const int acidIdx = (plan.bassMode + plan.bassVar + plan.archetype) & 7;
    const auto& ap = kAcidBank[acidIdx];
    const int rotA = (plan.bassVar & 3) * 2;  // 0, 2, 4, 6 step rotation for fresh pocket!
    uint16_t r0 = ap.r0;
    uint16_t r1 = ap.r1;
    uint16_t accM = rot16(ap.accMask, rotA);
    uint16_t sldM = rot16(ap.sldMask, rotA);
    uint16_t octM = rot16(ap.octMask, (plan.bassTurn & 3) * 2);

    if (opts.density == DiceDensity::Sparse) {
      r0 = thinMask(r0, true);
      r1 = thinMask(r1, true);
    } else if (opts.density == DiceDensity::Busy) {
      r0 |= uint16_t(0x6a6a & ~0x1111);
      r1 |= uint16_t(0x6e6a & ~0x1111);
    }

    const int fltShape = (plan.bassTurn + plan.spaceMood) & 3;
    const bool followChords = (style.style == S::AcidHouse || acidIdx == 2 || acidIdx == 6);
    const int pitchShift = (plan.bassVar & 4) ? 2 : 0;

    for (int at = 0; at < pattern.length; ++at) {
      const int bar = at / 16;
      const int beat = at % 16;
      const int bIdx = bar & 3;
      if (section == Section::Intro && bar < 2) continue;
      const uint16_t mask = (bar & 1) ? r1 : r0;
      const uint16_t mbit = static_cast<uint16_t>(1u << beat);
      if (!(mask & mbit)) continue;

      // Bar-locked note index so 303 groove repeats hypnotically instead of phase-drifting randomly!
      int barPos = 0;
      for (int k = 0; k < beat; ++k) barPos += ((mask >> k) & 1);

      const int cSlot = chordSlotAt(at, pattern.length, plan);
      const int baseDeg = followChords ? plan.progRoot[cSlot] : 0;
      int seqDeg = ap.deg[(barPos + ((bIdx == 3) ? 1 : 0)) & 7];
      if (seqDeg > 0 && pitchShift && (barPos & 1)) seqDeg += pitchShift;
      const int deg = baseDeg + seqDeg;

      const bool octJump = ((octM & mbit) != 0) || (bIdx == 3 && beat >= 12 && (barPos & 1));
      const bool accent = ((accM & mbit) != 0) || (bIdx == 3 && beat == 14);
      const bool slide = ((sldM & mbit) != 0) || (octJump && (mask & (1u << ((beat + 1) & 15))));

      // Classic TB-303 range (C2..C4 = 36..60): transpose by octaves only, never pitch-corrupting clamp!
      int note = moveDegrees(36 + root, deg, root, scale) + (octJump ? 12 : 0);
      note = clampOctave(note, 31, 64);

      // Strong dynamic contrast: accented notes >= 114 fire real synAcid accent!
      const int vel = clampi((accent ? 120 : 76) + int(random.below(9)) - 4, 52, 127);
      const int gate = slide ? 132 : (accent ? 88 : (acidIdx == 0 ? 96 : 56));
      auto& st = pattern.steps[1][at];
      writeNote(st, note, vel, gate);

      // 4 distinct 303 filter movement shapes per roll!
      int baseCut = 42;
      if (fltShape == 0) baseCut = 38 + bIdx * 12;                             // slow rising 4-bar sweep
      else if (fltShape == 1) baseCut = (bIdx == 1 || bIdx == 2) ? 62 : 40;   // middle-bar arch bloom
      else if (fltShape == 2) baseCut = 36 + (accent ? 26 : 0);               // dark bass + sharp accent spikes
      else baseCut = (bIdx & 1) ? 64 : 42;                                     // call-response dark/bright bars
      const int sweep = baseCut + (accent ? 20 : 0) + (section == Section::Drop ? 10 : 0);
      putFx(st, Fx::FLT, static_cast<uint8_t>(clampi(sweep, 32, 118)));
      if (slide) putFx(st, Fx::SLD, static_cast<uint8_t>(16 + (acidIdx & 1) * 6));
    }
    return;
  }

  // Build per-bar bass rhythm mask so we can compute exact legato/staccato distance!
  uint16_t bMask[4] = {};
  for (int b = 0; b < 4; ++b) {
    const int half = b & 1;
    if (!plan.variety) {
      bMask[b] = uint16_t(half ? (voice.rhythm >> 16) : (voice.rhythm & 0xffffu));
      continue;
    }
    switch (prof.bass) {
      case BS::RollingKbbb:
        bMask[b] = 0xeeee;
        break;
      case BS::OffbeatBounce:
        if (bm == 0) bMask[b] = 0x4444;                                         // classic offbeat 8ths
        else if (bm == 1) bMask[b] = 0xeeee;                                    // driving 16th rolling bass!
        else if (bm == 2) bMask[b] = half ? 0x6666 : 0x6664;                    // trance gallop
        else if (bm == 3) bMask[b] = half ? 0x4249 : 0x0949;                    // syncopated tresillo!
        else bMask[b] = half ? 0x4464 : 0x4444;                                 // octave bounce
        break;
      case BS::SubLock:
        if (style.style == S::ClicksCuts) {
          bMask[b] = (b & 1) ? 0 : uint16_t(1u << ((plan.bassVar & 1) ? 0 : 8));  // sparse sub points
        } else if (style.style == S::BleepBass) {
          bMask[b] = half ? 0x0041 : 0x0101;  // deep long Sheffield bleep sub
        } else if (bm == 0) bMask[b] = plan.kickMask[b] ? plan.kickMask[b] : 0x0001;
        else if (bm == 1) bMask[b] = uint16_t(plan.kickMask[b] | (half ? 0x0100 : 0x0040));
        else if (bm == 2) bMask[b] = euclid16(5 + half, 0);
        else if (bm == 3) bMask[b] = half ? 0x0401 : 0x0041;
        else bMask[b] = uint16_t((plan.kickMask[b] | 0x4001u) & ~0x1010u);
        break;
      case BS::ReeseMid:
        if (bm == 0) bMask[b] = half ? 0x0041 : 0x0101;                         // long dark Reese growl
        else if (bm == 1) bMask[b] = euclid16(5 + (plan.bassVar & 1), 0);       // syncopated mid-bass
        else if (bm == 2) bMask[b] = uint16_t(plan.kickMask[b] | 0x0080u);      // kick-locked wobble
        else if (bm == 3) bMask[b] = half ? 0x4404 : 0x0444;                    // offbeat bassline bounce
        else bMask[b] = half ? 0x0241 : 0x0841;                                 // broken UK/Neuro riff
        break;
      case BS::TechnoPulse:
        if (style.style == S::MinimalTechno) {
          bMask[b] = (bm & 1) ? uint16_t(half ? 0x0400 : 0x0044) : uint16_t(half ? 0x0404 : 0x0040);
        } else if (bm == 0) bMask[b] = 0x4444;
        else if (bm == 1) bMask[b] = half ? 0x6664 : 0x6666;
        else if (bm == 2) bMask[b] = euclid16(5 + (plan.bassVar & 1), 2);
        else if (bm == 3) bMask[b] = half ? 0x0400 : 0x0040;
        else bMask[b] = half ? 0x8842 : 0x0294;
        break;
      case BS::FunkSync:
        if (bm == 0) bMask[b] = half ? 0x5105 : 0x0849;
        else if (bm == 1) bMask[b] = euclid16(6 + half, 0);
        else if (bm == 2) bMask[b] = half ? 0x9084 : 0x0a41;
        else if (bm == 3) bMask[b] = half ? 0x4211 : 0x0341;
        else bMask[b] = half ? 0x4825 : 0x1241;
        break;
      case BS::EighthDrive:
        if (bm == 0) bMask[b] = 0x5555;                                         // steady 8ths
        else if (bm == 1) bMask[b] = half ? 0x55d5 : 0x5555;                    // 8ths + 16th turnaround
        else if (bm == 2) bMask[b] = half ? 0x1555 : 0x5155;                    // driving with rests
        else bMask[b] = euclid16(6 + (bm & 1) * 2, 0);                          // syncopated post-punk
        break;
      case BS::GabberTail:
        bMask[b] = (bm & 1) ? uint16_t(half ? 0x4040 : 0x0404) : uint16_t(half ? 0x0400 : 0x0040);
        if (opts.density == DiceDensity::Busy) bMask[b] |= 0x4000;
        break;
      case BS::DronePedal:
        bMask[b] = (bm & 1) ? 0x0001 : (half ? 0x0000 : 0x0001);
        break;
      default:
        bMask[b] = uint16_t(half ? (voice.rhythm >> 16) : (voice.rhythm & 0xffffu));
        break;
    }
    if (!ambient) {
      if (opts.density == DiceDensity::Sparse) {
        if (prof.bass == BS::RollingKbbb) bMask[b] = 0x4444;
        else bMask[b] = thinMask(bMask[b], true);
      } else if (opts.density == DiceDensity::Busy) {
        if (prof.bass == BS::RollingKbbb) {
          bMask[b] |= (half ? 0x1000 : 0x0000);
        } else if (prof.bass == BS::OffbeatBounce || prof.bass == BS::TechnoPulse ||
                   prof.bass == BS::EighthDrive) {
          bMask[b] |= uint16_t(half ? 0xaa2a : 0x2a8a);
        } else if (prof.bass == BS::SubLock || prof.bass == BS::ReeseMid || prof.bass == BS::FunkSync) {
          bMask[b] |= euclid16(8 + half * 2, 0);
        } else if (prof.bass == BS::GabberTail) {
          bMask[b] |= 0x4444;
        }
      }
    }
  }

  for (int at = 0; at < pattern.length; ++at) {
    const int bar = at / 16;
    const int beat = at % 16;
    const int bIdx = bar & 3;
    const int half = bar & 1;

    if (section == Section::Intro && !ambient && bar < 2) continue;
    if (isAnswer(section) && style.style == S::DarkPsy && at >= pattern.length - 8) continue;
    if (!(bMask[bIdx] & (1u << beat))) continue;

    const int cSlot = chordSlotAt(at, pattern.length, plan);
    const int cRoot = plan.progRoot[cSlot];
    int deg = cRoot;
    int octAdd = 0;
    bool slide = false;

    // Distance to next bass hit in this bar for crisp vs legato gate shaping
    int dist = 1;
    while (beat + dist < 16 && !(bMask[bIdx] & (1u << (beat + dist)))) ++dist;
    int gate = clampi(dist * 76, 56, 360);
    int vel = voice.velocity;

    if (!plan.variety) {
      deg = cRoot + degree(voice.degrees[(at / 2) % std::strlen(voice.degrees)]);
      gate = voice.gate;
    } else if (prof.bass == BS::RollingKbbb) {
      gate = (beat % 4 == 3) ? 60 : 72;
      vel = (beat % 4 == 2) ? (voice.velocity + 8) : (beat % 4 == 1 ? voice.velocity - 5 : voice.velocity);
      if (bar == 3 && beat >= 13 && (plan.bassTurn & 1)) {
        deg = cRoot + (beat == 15 ? 4 : 0);
        if (style.style == S::FullOn && beat == 14) octAdd = 12;
      }
    } else if (prof.bass == BS::DronePedal) {
      gate = 780;
    } else {
      // Musical bass motion: walking chord tones / octave jumps / fifth pickups!
      if (bm == 4 || (prof.bass == BS::OffbeatBounce && (beat % 4 == 2))) octAdd = 12;
      if (bm == 2 && beat >= 6) {
        // Melodic walking bass moves through 3rd / 5th / 7th of the active chord!
        deg = cRoot + ((beat >= 12) ? 4 : (beat >= 8 ? 2 : 6));
      } else if (beat >= 12 && half) {
        // Turnaround approach into next bar
        deg = cRoot + ((plan.bassTurn % 3 == 0) ? 4 : (plan.bassTurn % 3 == 1 ? -1 : 2));
        if (prof.bass == BS::SubLock || prof.bass == BS::ReeseMid) slide = (plan.bassTurn & 1);
      } else if (prof.bass == BS::FunkSync && (beat == 6 || beat == 10)) {
        deg = cRoot + (beat == 6 ? 4 : 2);
      }
      if (bm == 3 && prof.bass == BS::SubLock) gate = std::min(460, dist * 95);  // extra deep legato sub
      if (prof.bass == BS::EighthDrive) vel = (beat % 4 == 0) ? (voice.velocity + 7) : (voice.velocity - 10);
    }

    int note = moveDegrees(voice.octave + root, deg, root, scale) + octAdd;
    while (note < 31) note += 12;
    while (note > 58 && !octAdd) note -= 12;

    auto& st = pattern.steps[1][at];
    writeNote(st, note, vel + int(random.below(7)) - 3, gate);
    if (slide) putFx(st, Fx::SLD, 16);
    if (prof.bass == BS::RollingKbbb && plan.variety >= 30 && (beat % 4 == 2))
      putFx(st, Fx::FLT, static_cast<uint8_t>(clampi(48 + bIdx * 6 + (bm * 3), 42, 78)));
    if (ambient) {
      if (section == Section::Outro && at >= pattern.length / 2) {
        st = Step{};
        st.note = kNoteOff;
      } else {
        putFx(st, Fx::TIE, 1);
      }
    }
  }
}

// -----------------------------------------------------------------------------
// 7. Procedural Melody, Counterpoint, Chords & Aux Writer (Roles 2..5)
// -----------------------------------------------------------------------------
int toneHighCap(Tone tone) {
  switch (tone) {
    case T::Stab: case T::SoftKey: case T::GarageOrgan: case T::Organ: case T::Reed:
    case T::DubChord: case T::RaveStab: return 77;  // F5 max — warm body, never thin/shrill
    case T::Reese: case T::Growl: case T::Acid: case T::PsySweep: return 72;
    default: return 86;  // D6 max for bells/glass/leads
  }
}

void writeMelody(DicePat& pattern, int role, const Score& style, const DiceOpts& opts, Section section,
                 int root, ScaleType scale, Rng& random, int take, const Composition& plan,
                 bool allowPolymeter) {
  const auto& prof = styleProfile(style.style);
  Line voice = style.voices[role - 1];
  if (plan.variety) voice.tone = plan.voiceTone[role - 1];

  const bool ambient = style.pulse == P::Drone;
  const bool bed = isBed(voice.tone);
  const bool isLead = (role == plan.leadRole);
  const bool isReply = (role == plan.answerRole && !bed);
  const int chord = chordFor(style.style, voice.tone, role);
  const bool dark = isDarkStyle(prof);

  // Subtle register shift on lead across concepts — keep whole 1-octave motif cleanly inside [lo, hi]!
  if (isLead && plan.variety && !bed) {
    const int minOct = (voice.tone == T::Reese || voice.tone == T::Growl) ? 36 : 48;
    const int maxOct = (toneHighCap(voice.tone) <= 77) ? 60 : 60;
    voice.octave = static_cast<int8_t>(clampi(int(voice.octave) + int(plan.leadOctShift), minOct, maxOct));
  }

  // Native tracker Polymeter & TrackSpeed for hypnotic / polyrhythmic / ambient styles!
  if (allowPolymeter && prof.polymeter && pattern.length >= 32 && plan.variety) {
    if (style.style == S::HypnoticTechno && role == 2) {
      constexpr uint8_t polyLens[] = {10, 12, 14, 20};
      pattern.trackLen[role] = polyLens[plan.archetype % 4];
    } else if (style.style == S::PolyrhythmicIdm && (role == 2 || role == 3)) {
      pattern.trackLen[role] = (role == 2) ? (11 + (plan.archetype & 1)) : (14 + (plan.archetype & 1));
    } else if (style.style == S::GenerativeAmbient && role >= 2) {
      constexpr uint8_t genLens[] = {36, 44, 52, 60};
      pattern.trackLen[role] = std::min<uint8_t>(pattern.length, genLens[(role - 2 + plan.archetype) % 4]);
      if (bed) pattern.trackSpeed[role] = uint8_t(TrackSpeed::Half);
    } else if ((style.style == S::SpaceAmbient || style.style == S::DarkAmbient) && bed && role >= 2) {
      pattern.trackSpeed[role] = uint8_t(TrackSpeed::Half);
    } else if (style.style == S::BerlinSchool && role == 3) {
      pattern.trackSpeed[role] = uint8_t(TrackSpeed::Half);
    }
  }

  const int writeLen = pattern.trackLen[role] ? pattern.trackLen[role] : pattern.length;
  const int count = std::max(1, int(std::strlen(voice.degrees)));
  const int width = std::max(1, scaleDegrees(scale));

  // Select precomputed 4-bar mask for this track (beds ALWAYS use clean spacious chord boundaries!)
  uint16_t barMask[4] = {};
  if (bed && plan.variety) {
    const int bMode = (plan.auxMode + role) % 4;
    for (int b = 0; b < 4; ++b) {
      if (style.style == S::LiquidDnb && role == 5) barMask[b] = (b % 2 == 0) ? 0x0001 : 0x0000;
      else if (plan.slowHarmony && (b & 1)) barMask[b] = 0;
      else if (bMode == 0) barMask[b] = 0x0001;
      else if (bMode == 1) barMask[b] = (b & 1) ? 0x0000 : 0x0001;
      else if (bMode == 2) barMask[b] = (b & 1) ? 0x0010 : 0x0001;
      else barMask[b] = (b == 0 || b == 2) ? 0x0004 : 0x0001;
    }
  } else if (isLead) {
    for (int b = 0; b < 4; ++b) barMask[b] = plan.leadMask[b];
    if (writeLen <= 16 && !barMask[0]) barMask[0] = barMask[1] ? barMask[1] : 0x0001;
  } else if (isReply) {
    for (int b = 0; b < 4; ++b) barMask[b] = plan.answerMask[b];
  } else if (role >= 4) {
    for (int b = 0; b < 4; ++b) barMask[b] = plan.auxMask[role - 4][b];
  } else {
    for (int b = 0; b < 4; ++b) barMask[b] = plan.auxMask[0][b];
  }

  // Apply Density (SPARSE / BUSY) before computing inter-note gates & phrase endpoints!
  if (opts.density == DiceDensity::Sparse) {
    if (bed) {
      if (writeLen >= 32) { barMask[1] = 0; barMask[2] = 0; barMask[3] = 0; }
    } else if (isLead) {
      for (int b = 0; b < 4; ++b) {
        barMask[b] = thinMask(barMask[b], true);
        if ((b & 1) && popcount16(barMask[b]) > 3) barMask[b] = thinMask(barMask[b], true);
      }
    } else if (isReply) {
      for (int b = 0; b < 4; ++b) {
        barMask[b] = (b == 0 || b == 2) ? thinMask(barMask[b], false) : 0;
      }
    } else {
      for (int b = 0; b < 4; ++b) {
        barMask[b] = (b == 1 || b == 3) ? thinMask(barMask[b], false) : 0;
      }
    }
  } else if (opts.density == DiceDensity::Busy) {
    if (bed) {
      if (!(style.style == S::LiquidDnb && role == 5)) {
        for (int b = 0; b < 4; ++b) barMask[b] |= 0x0001;
      }
    } else if (ambient) {
      for (int b = 0; b < 4; ++b) {
        barMask[b] |= isLead ? euclid16(4 + (b & 1), b * 2)
                             : uint16_t((b & 1) ? 0x0410 : 0x0104);
      }
    } else if (isLead) {
      for (int b = 0; b < 4; ++b) {
        barMask[b] |= (chord >= 0) ? euclid16(7 + (b & 1) * 2, (b * 2) % 4)
                                   : euclid16(10 + (b & 1) * 2, (b * 3) % 4);
      }
    } else if (isReply) {
      for (int b = 0; b < 4; ++b) barMask[b] |= euclid16(7 + (b & 1), 2 + (b % 3));
    } else {
      for (int b = 0; b < 4; ++b) barMask[b] |= euclid16(5 + (role & 1) * 2, (role * 3 + b) & 7);
    }
  }

  int ordinal = 0;
  int barNote = 0;
  int lastLeadAt = -1;
  int lastBar1LeadAt = -1;
  if (isLead) {
    for (int at = writeLen - 1; at >= 0; --at) {
      if (barMask[(at / 16) & 3] & (1u << (at % 16))) {
        if (lastLeadAt < 0) lastLeadAt = at;
        if (at < 32 && lastBar1LeadAt < 0) lastBar1LeadAt = at;
      }
    }
  }

  for (int at = 0; at < writeLen; ++at) {
    const int bar = at / 16;
    const int beat = at % 16;
    const int bIdx = bar & 3;
    if (beat == 0) barNote = 0;  // Lock motif phrase cleanly to bar boundaries!
    if (!plan.variety && at % 32 == 0) ordinal = 0;
    int nudge = 0;

    bool trigger = false;
    if (style.style == S::PolyrhythmicIdm && (role == 2 || role == 3) && !allowPolymeter) {
      const int divisions = (role == 2) == bool(take & 1) ? 5 : 3;
      for (int pulse = 0; pulse < divisions; ++pulse) {
        const int pos = pulse * 1600 / divisions;
        const int step = (pos + 50) / 100;
        if (beat == step) { nudge = pos - step * 100; trigger = true; break; }
      }
    } else {
      trigger = (barMask[bIdx] & (1u << beat)) != 0;
    }

    if (!trigger) continue;
    const int n = ordinal++;
    const int bn = barNote++;

    // Section arrangement filtering
    if (section == Section::Break) {
      if (!bed && !isLead) continue;
      if (isLead && !ambient && (bar & 1) == 0 && beat > 4) continue;
    } else if (section == Section::Outro) {
      if (!bed && (bar >= 2 || n % 2 == 1)) continue;
    } else if (section == Section::Intro) {
      if (!bed && !isLead && n % 2 == 1) continue;
      if (isReply && bar < 2) continue;
    }

    // Harmonic coordinate & chord
    const int cSlot = chordSlotAt(at, writeLen, plan);
    const int cRoot = plan.progRoot[cSlot];
    const uint8_t activeChord = (chord >= 0) ? ((chord == kChordNinth || chord == kChordPower) ? uint8_t(chord) : plan.progChord[cSlot]) : 0;
    const uint8_t activeInv = (chord >= 0) ? plan.progInv[cSlot] : 0;

    // Compute distance to next attack on this track -> true musical legato/staccato phrasing!
    int dist = 1;
    while (at + dist < writeLen && dist < 16) {
      const int nx = at + dist;
      if (barMask[(nx / 16) & 3] & (1u << (nx % 16))) break;
      ++dist;
    }

    // Pitch generation: bar-locked A-B-A-C hooks, consonant chord gravity, zero random key mashing!
    int note = 60;
    if (!plan.variety) {
      const int delta = degree(voice.degrees[n % count]);
      note = moveDegrees(voice.octave + root, cRoot + delta, root, scale);
    } else if (bed) {
      int deg = cRoot;
      if (chord < 0) deg = cRoot + (role == 5 ? 4 : (role == 4 ? 2 : 0));
      note = moveDegrees(voice.octave + root, deg, root, scale);
    } else if (chord >= 0 && isLead) {
      // Chordal foreground keys/organs/stabs: rooted in the progression, subtle variation cadence only!
      int deg = cRoot;
      if (isAnswer(section) && at >= 8 && (at == lastBar1LeadAt || at == lastLeadAt)) {
        deg = cRoot + ((plan.motifCadence & 1) ? 4 : 2);
      }
      note = moveDegrees(voice.octave + root, deg, root, scale);
    } else if (chord >= 0) {
      note = moveDegrees(voice.octave + root, cRoot, root, scale);
    } else if (isLead) {
      // Bar 0 & Bar 2 play A phrase [0..7]; Bar 1 & Bar 3 play B answer [8..15]!
      const int slot = ((bIdx & 1) ? 8 : 0) + (bn & 7);
      int cDeg = plan.motifDeg[slot];
      // Cadential resolution on the final phrase end (bar 3, second half)
      if (bIdx == 3 && (at == lastLeadAt || beat >= 12)) {
        cDeg = (plan.motifCadence & 1) ? 0 : 2;
      }
      // In Variation / Drop: keep opening 8 steps identical (memorability!), lift answer ending!
      if (isAnswer(section) && at >= 8) {
        if (at == lastBar1LeadAt || at == lastLeadAt) cDeg = (cDeg % width == 0) ? 2 : 0;
        else if (bIdx == 3 && beat >= 8) cDeg += 2;
      }
      // Strong beats (0, 4, 8, 12) & phrase end snap strictly to active chord triad tones!
      const bool strongBeat = (beat % 4 == 0) || (at == lastLeadAt);
      note = voiceLeadPitch(voice.octave, root, scale, cRoot, cDeg, strongBeat, dark);
      if (section == Section::Drop && (voice.tone == T::TranceLead || voice.tone == T::Bright) && bIdx >= 2)
        note = std::min(86, note + 12);
    } else if (isReply) {
      // Reply (T4): clean chord-tone echo/answer ONLY in T3's gaps — never random noodling!
      static constexpr int8_t kReplyTriad[4] = {4, 2, 0, 2};
      const int stepDeg = kReplyTriad[(bn + (plan.answerVar & 1)) & 3];
      const int echoDeg = ((plan.answerVar & 2) && bn < 2) ? (plan.motifDeg[bn] + 2) : (cRoot + stepDeg);
      note = voiceLeadPitch(voice.octave, root, scale, cRoot, echoDeg, true, false);
      if (style.style == S::JumpUp && role == 3 && isAnswer(section) && bIdx == 3) note += 12;
    } else {
      // Aux (T5 / T6): strictly harmonic chord tones (root, 5th, 3rd, octave) — pure harmonic glue!
      static constexpr int8_t kAuxChord[4] = {0, 4, 2, 7};
      const int deg = cRoot + kAuxChord[(bn + role) & 3];
      note = moveDegrees(voice.octave + root, deg, root, scale);
    }

    // Clean register clamping without cross-bar octave drift
    if (plan.variety && !bed) {
      const int lo = (voice.tone == T::Reese || voice.tone == T::Growl) ? 36 : 48;
      const int hi = toneHighCap(voice.tone);
      note = clampOctave(note, lo, hi);
    }

    // Dynamic gate driven by PhraseMode & inter-note distance (huge impact on feel!)
    int gate = voice.gate;
    if (bed) {
      gate = (style.style == S::LiquidDnb && role == 5) ? 790 : (plan.slowHarmony ? 760 : 640);
      if (!isPeak(section)) gate = 740;
    } else if (plan.variety) {
      if (isLead) {
        switch (plan.phraseMode) {
          case PM::Cantabile:   gate = clampi(dist * 90, 180, 520); break;
          case PM::ArpOstinato: gate = clampi(dist * 58, 50, 115); break;
          case PM::Syncopated:  gate = (beat % 4 == 0) ? clampi(dist * 80, 110, 280) : clampi(dist * 62, 65, 160); break;
          case PM::CallAndRest: gate = (bIdx & 1) ? clampi(dist * 92, 200, 460) : clampi(dist * 66, 70, 175); break;
          case PM::ChordStab:   gate = (plan.archetype & 1) ? clampi(dist * 55, 85, 175) : clampi(dist * 84, 170, 380); break;
        }
      } else if (isReply) {
        gate = (plan.phraseMode == PM::Cantabile) ? clampi(dist * 56, 55, 120) : clampi(dist * 74, 90, 260);
      } else {
        gate = clampi(dist * 68, 65, 240);
      }
      if (style.style == S::ClicksCuts) gate = std::min(gate, 60);
    }

    // Velocity phrasing
    int vel = voice.velocity + int(random.below(9)) - 4;
    if (!bed) {
      if (beat == 0 || beat == 8) vel += 7;
      else if (beat % 4 == 2) vel += 3;
      else vel -= 4;
    }
    if (section == Section::Build) vel += (bar * 5);

    auto& st = pattern.steps[role][at];
    writeNote(st, note, vel, gate);

    if (nudge) putFx(st, Fx::NDG, static_cast<uint8_t>(static_cast<int8_t>(nudge)));
    if (chord >= 0) {
      uint8_t inv = activeInv;
      if (isLead && isAnswer(section) && at == lastLeadAt) inv = static_cast<uint8_t>((inv + 1) & 3);
      putFx(st, Fx::CHD, chordValue(activeChord, inv));
    }

    // Expressive per-step FX locks
    if (section == Section::Build && (isLead || bed)) {
      putFx(st, Fx::FLT, static_cast<uint8_t>(clampi(44 + (at * 64) / std::max(1, writeLen), 42, 112)));
    } else if (style.style == S::DarkPsy && role == 2) {
      putFx(st, Fx::FLT, static_cast<uint8_t>(52 + (n % 3) * 8 + (bIdx * 4)));
    } else if (voice.tone == T::Acid) {
      putFx(st, Fx::FLT, static_cast<uint8_t>(clampi(52 + bIdx * 9 + (n % 3) * 7, 42, 112)));
      if (n % 3 == 1) st.vel = static_cast<uint8_t>(std::min(127, int(st.vel) + 16));
      if (n % 4 == 2) putFx(st, Fx::SLD, 18);
    } else if (isLead && plan.phraseMode == PM::ArpOstinato && plan.variety >= 30 && (n % 4 == 0)) {
      // Subtle filter breathing across 4-bar arp phrases
      putFx(st, Fx::FLT, static_cast<uint8_t>(clampi(62 + bIdx * 8 + (beat / 4) * 3, 52, 108)));
    }

    if (isLead && !bed && (isAnswer(section) || section == Section::Break) && bIdx == 3 && beat >= 8) {
      if (voice.tone == T::TranceLead || voice.tone == T::Bright || voice.tone == T::SoftKey ||
          voice.tone == T::PsySweep || voice.tone == T::Bell || voice.tone == T::Pluck) {
        putFx(st, Fx::DLY, style.style == S::FullOn ? 34 : 50);
      }
    }
    if ((style.style == S::Idm || style.style == S::Braindance || style.style == S::ClicksCuts) &&
        role >= 3 && !bed && plan.variety >= 30 && (n % 3 == 1)) {
      putFx(st, Fx::PAN, static_cast<uint8_t>(36 + (n * 19) % 56));
    }
    if (ambient && bed && style.style != S::ClicksCuts && (role == 1 || voice.tone == T::Drone)) {
      if (section == Section::Outro && at >= writeLen / 2) {
        st = Step{};
        st.note = kNoteOff;
      } else {
        putFx(st, Fx::TIE, 1);
      }
    }
  }
}

}  // namespace

// -----------------------------------------------------------------------------
// Public API of dice_detail
// -----------------------------------------------------------------------------
const Score* score(Style style) {
  for (const auto& spec : scores)
    if (spec.style == style) return &spec;
  return nullptr;
}

const StyleProfile& styleProfile(Style style) {
  for (const auto& entry : profiles)
    if (entry.style == style) return entry.profile;
  return profiles[0].profile;
}

uint16_t compositionBpm(const Score& style, const Composition& plan) {
  return static_cast<uint16_t>(clampi(int(style.bpm) + int(plan.bpmDelta), 40, 220));
}

Composition composition(const Score& style, uint32_t seed, int take, int variety) {
  Composition plan;
  plan.seed = seed;
  plan.variant = static_cast<uint8_t>(take & 15);
  plan.family = static_cast<uint8_t>(compositionFamily(plan.variant));
  plan.variety = static_cast<uint8_t>(clampi(variety, 0, 100));
  plan.scale = style.scale;

  for (const auto& source : styleTakes) {
    if (source.style != style.style) continue;
    plan.leadRole = source.leadRole;
    plan.answerRole = (source.leadRole == 2) ? 3 : 4;
    if (variety) plan.take = &source.takes[plan.family];
    break;
  }

  const auto& prof = styleProfile(style.style);
  Rng rng(seed ^ (uint32_t(plan.variant + 1) * 0x9e3779b9u) ^ (uint32_t(static_cast<uint16_t>(style.style)) << 16));

  // 1) High-level compositional concept (ties concept to family so consecutive rolls jump worlds!)
  plan.archetype = static_cast<uint8_t>((plan.family + rng.below(2) * 0) & 3);  // 4 distinct concepts per family
  plan.spaceMood = static_cast<uint8_t>(rng.below(4));
  plan.drumMode = static_cast<uint8_t>((plan.family + rng.below(5)) % 5);
  plan.bassMode = static_cast<uint8_t>((plan.family + rng.below(5)) % 5);
  plan.melodyStyle = static_cast<uint8_t>((plan.family + rng.below(6)) % 6);
  plan.formPattern = static_cast<uint8_t>(rng.below(4));
  plan.auxMode = static_cast<uint8_t>(rng.below(5));

  // Choose PhraseMode across the 5 radically different musical textures (within genre bounds!)
  static constexpr PM kPhraseForLead[][4] = {
    {PM::Cantabile,   PM::Syncopated,  PM::ArpOstinato, PM::CallAndRest}, // MelodicHook
    {PM::ArpOstinato, PM::Cantabile,   PM::Syncopated,  PM::CallAndRest}, // ArpSeq
    {PM::ChordStab,   PM::Syncopated,  PM::CallAndRest, PM::Cantabile},   // ChordComp
    {PM::CallAndRest, PM::Syncopated,  PM::ArpOstinato, PM::Cantabile},   // PsyCall
    {PM::Syncopated,  PM::CallAndRest, PM::Cantabile,   PM::ArpOstinato}, // BassHook
    {PM::ChordStab,   PM::ChordStab,   PM::ChordStab,   PM::ChordStab},   // DubPoly
    {PM::CallAndRest, PM::ChordStab,   PM::Syncopated,  PM::Cantabile},   // AcidCounter
    {PM::ChordStab,   PM::ArpOstinato, PM::Syncopated,  PM::CallAndRest}, // RaveAnthem
    {PM::CallAndRest, PM::ArpOstinato, PM::ChordStab,   PM::Syncopated},  // TechStab
    {PM::Syncopated,  PM::CallAndRest, PM::ArpOstinato, PM::ChordStab},   // IndustrialCall
    {PM::Syncopated,  PM::Cantabile,   PM::ArpOstinato, PM::CallAndRest}, // IdmFrag
    {PM::Cantabile,   PM::Cantabile,   PM::CallAndRest, PM::Syncopated},  // AmbientDrift
  };
  plan.phraseMode = kPhraseForLead[static_cast<int>(prof.lead)][(plan.archetype + rng.below(2)) & 3];
  // Darkwave keeps singing/melodic phrasing over its driving 8th-note bass (never 16th arp clutter)
  if (style.style == S::Darkwave && plan.phraseMode == PM::ArpOstinato)
    plan.phraseMode = (plan.archetype & 1) ? PM::Cantabile : PM::CallAndRest;
  // Acid House keeps 2/4 clap/snare energy
  if (style.style == S::AcidHouse && plan.drumMode == 3) plan.drumMode = 0;

  // Lead octave bias (-12, 0, or +12) for fresh register per roll
  if (variety >= 25 && style.style != S::DubTechno && style.pulse != P::Drone) {
    const int octPick = rng.below(5);
    plan.leadOctShift = (octPick == 0) ? -12 : (octPick == 4 ? 12 : 0);
  }

  // 2) Tempo & Scale variation
  if (variety > 0 && prof.bpmSpan > 0) {
    const int span = std::max(1, int(prof.bpmSpan) * std::min(100, variety + 35) / 100);
    plan.bpmDelta = static_cast<int8_t>(int(rng.below(span * 2 + 1)) - span);
  }
  if (variety >= 25 && rng.below(2) == 0) {
    plan.scale = prof.altScale;
  }

  // 3) Harmonic progression + smooth voice-leading inversions
  const ProgSpec* pool = kProgMinorAnthem;
  int poolSize = 6;
  plan.slowHarmony = false;
  switch (prof.harmony) {
    case HS::StaticPedal:  pool = kProgStatic;      poolSize = 6; plan.slowHarmony = true; break;
    case HS::PhrygianDark: pool = kProgPhrygian;    poolSize = 6; plan.slowHarmony = true; break;
    case HS::DubModal:     pool = kProgDub;         poolSize = 6; plan.slowHarmony = true; break;
    case HS::MinorAnthem:  pool = kProgMinorAnthem; poolSize = 8; break;
    case HS::MajorLift:    pool = kProgMajorLift;   poolSize = 6; break;
    case HS::DorianSoul:   pool = kProgDorianSoul;  poolSize = 6; break;
    case HS::GarageMinor:  pool = kProgGarageMinor; poolSize = 6; break;
    case HS::DnBModal:     pool = kProgDnBModal;    poolSize = 6; plan.slowHarmony = (style.style == S::HalftimeDnb); break;
    case HS::AmbientModal: pool = kProgAmbient;     poolSize = 6; plan.slowHarmony = true; break;
    case HS::IdmColor:     pool = kProgIdm;         poolSize = 6; break;
  }
  if (!variety) {
    for (int i = 0; i < 4; ++i) {
      plan.progRoot[i] = static_cast<int8_t>(degree(style.harmony[i]));
      plan.progChord[i] = kChordTriad;
      plan.progInv[i] = 0;
    }
  } else {
    const auto& chosen = pool[rng.below(poolSize)];
    const int root0Midi = moveDegrees(48, chosen.roots[0], 0, plan.scale);
    uint8_t baseTones[4];
    const int baseCount = chordNotes(static_cast<uint8_t>(clampi(root0Midi, 24, 96)),
                                     chordValue(chosen.chords[0], 0), 0, plan.scale, baseTones);
    int refPitch = root0Midi + 7;
    if (baseCount > 0) {
      int sum = 0;
      for (int k = 0; k < baseCount; ++k) sum += baseTones[k];
      refPitch = sum / baseCount;
    }
    for (int i = 0; i < 4; ++i) {
      plan.progRoot[i] = chosen.roots[i];
      plan.progChord[i] = chosen.chords[i];
      plan.progInv[i] = (i == 0) ? 0 : smoothInversion(moveDegrees(48, chosen.roots[i], 0, plan.scale),
                                                       chosen.chords[i], refPitch, 0, plan.scale);
    }
  }

  // 4) Independent groove, timbre & ensemble selectors
  plan.kickVar = static_cast<uint8_t>(rng.below(16));
  plan.snareVar = static_cast<uint8_t>(rng.below(8));
  plan.hatVar = static_cast<uint8_t>(rng.below(16));
  plan.openHatVar = static_cast<uint8_t>(rng.below(12));
  plan.percVar = static_cast<uint8_t>(rng.below(12));
  plan.ghostVar = static_cast<uint8_t>(rng.below(12));
  plan.fillVar = static_cast<uint8_t>(rng.below(8));

  plan.bassVar = static_cast<uint8_t>(rng.below(16));
  plan.bassTurn = static_cast<uint8_t>(rng.below(12));
  plan.motifCadence = static_cast<uint8_t>(rng.below(8));
  plan.answerVar = static_cast<uint8_t>(rng.below(12));
  plan.dubProg = static_cast<uint8_t>(rng.below(6));
  plan.dubRhythm = static_cast<uint8_t>(rng.below(6));
  plan.songArc = plan.family;

  for (int r = 0; r < kDiceRoles; ++r) {
    plan.timbreVar[r] = static_cast<uint8_t>(rng.below(4));
    plan.timbreShade[r] = static_cast<int8_t>(int(rng.below(29)) - 14);
  }

  // 5) Build style-coherent ensemble, unique 16-step motif, and coordinated 4-bar rhythms!
  buildEnsemble(style, prof, plan, rng);
  buildMotif(prof, plan, rng);
  computeKickMask(style, prof, plan);
  computeTrackRhythms(style, plan, rng);
  return plan;
}

const char* roleName(const Score& style, int track) {
  if (!track) return "DRUMS";
  if (style.style == S::DubTechno && track >= 2 && track <= 4) {
    constexpr const char* notes[] = {"MINOR 3", "MINOR 7", "NINTH"};
    return notes[track - 2];
  }
  return toneName(style.voices[track - 1].tone);
}

const char* roleName(const Score& style, int track, const Composition& plan) {
  if (!track) return "DRUMS";
  if (style.style == S::DubTechno && track >= 2 && track <= 4) {
    constexpr const char* notes[] = {"MINOR 3", "MINOR 7", "NINTH"};
    return notes[track - 2];
  }
  return toneName(plan.variety ? plan.voiceTone[track - 1] : style.voices[track - 1].tone);
}

void writePart(DicePat& pattern, int role, const Score& identity, const DiceOpts& opts,
               Section section, int root, ScaleType scale, uint32_t seed, int take,
               const Composition& plan, bool allowPolymeter) {
  Rng random(seed ^ (0x9e3779b9u * (role + 1)) ^ static_cast<uint16_t>(identity.style));
  if (role == 0) {
    writeDrums(pattern, identity, opts, section, plan, random);
  } else if (identity.style == Style::DubTechno) {
    writeDub(pattern, role, opts, section, root, plan, random);
  } else if (role == 1) {
    writeBass(pattern, identity, opts, section, root, scale, plan, random);
  } else {
    writeMelody(pattern, role, identity, opts, section, root, scale, random, take, plan, allowPolymeter);
  }
}

Section sectionOf(DiceForm form, int index) {
  constexpr Section order[][6] = {
      {Section::Main, Section::Variation, Section::Break, Section::Drop},
      {Section::Intro, Section::Main, Section::Variation, Section::Outro},
      {Section::Intro, Section::Main, Section::Break, Section::Build, Section::Drop, Section::Outro}};
  return order[static_cast<int>(form)][index];
}

void writeSong(DiceSong& song, const Score& style, DiceForm form, const Composition& plan) {
  enum class Mix : uint8_t { Full, Theme, NoReply, NoBed };
  struct Scene { uint8_t pattern = 255; Mix mix = Mix::Full; };
  using M = Mix;
  static constexpr Scene arcs[][kCompositionFamilies][12] = {
      // CLASSIC: 0=MAIN, 1=FILL, 2=BREAK, 3=DROP
      {{{0, M::Theme}, {0, M::NoReply}, {0}, {1}, {2}, {3, M::NoReply}, {3}, {0}},
       {{0, M::NoBed}, {0}, {1}, {2}, {2, M::Theme}, {3}, {3}, {1}},
       {{0, M::Theme}, {0}, {1, M::NoBed}, {2}, {3, M::Theme}, {3}, {1}, {0}},
       {{0, M::NoReply}, {0}, {1}, {2}, {3}, {3, M::NoBed}, {3}, {0}}},
      // DEVELOP: 0=INTRO, 1=MAIN, 2=VAR, 3=OUTRO
      {{{0, M::Theme}, {0}, {1, M::NoReply}, {1}, {2}, {1, M::NoBed}, {2}, {3}},
       {{0}, {1, M::Theme}, {1}, {2, M::NoReply}, {2}, {1}, {2}, {3}},
       {{0, M::Theme}, {1, M::NoBed}, {1}, {2}, {1, M::Theme}, {1}, {2}, {3}},
       {{0, M::NoReply}, {0}, {1}, {2, M::NoBed}, {1}, {2}, {2, M::NoReply}, {3}}},
      // ARRANGE: 0=INTRO, 1=MAIN, 2=BREAK, 3=BUILD, 4=DROP, 5=OUTRO
      {{{0, M::Theme}, {0}, {1, M::NoReply}, {1}, {2}, {3}, {4}, {4, M::NoBed}, {5}},
       {{0}, {1, M::Theme}, {1}, {2}, {3}, {4, M::NoReply}, {4}, {1}, {5}},
       {{0, M::Theme}, {1, M::NoBed}, {1}, {2}, {3}, {4}, {4}, {5}},
       {{0, M::NoReply}, {0}, {1}, {2, M::Theme}, {3}, {4}, {4}, {1, M::NoReply}, {5}}},
  };
  song = DiceSong{};
  const uint16_t theme = style.style == S::DubTechno ? 0x1c : uint16_t(1u << plan.leadRole);
  uint16_t beds = 0;
  for (int role = 3; role < kDiceRoles; ++role)
    if (isBed(plan.variety ? plan.voiceTone[role - 1] : style.voices[role - 1].tone)) beds |= 1u << role;
  const int reply = plan.answerRole < kDiceRoles ? plan.answerRole : 4;
  for (const auto& scene : arcs[static_cast<int>(form)][plan.songArc % kCompositionFamilies]) {
    if (scene.pattern == 255) break;
    const auto slot = song.songLen++;
    song.song[slot] = scene.pattern;
    const uint16_t mix[] = {0, 0x3c, uint16_t(1u << reply), beds};
    song.songMute[slot] = mix[static_cast<int>(scene.mix)] & ~theme;
  }
}

}  // namespace mt::dice_detail

namespace mt {
const char* diceTrackName(int genre, int style, int track) {
  const auto* identity = dice_detail::score(diceStyleKey(genre, style));
  return identity && track >= 0 && track < kDiceRoles ? dice_detail::roleName(*identity, track) : "-";
}
}  // namespace mt
