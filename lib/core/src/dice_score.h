#pragma once
#include "dice.h"

namespace mt::dice_detail {

constexpr int kDiceKitLanes = 6;
constexpr int kDiceKitMinLanes = 4;

enum class Pulse : uint8_t { Straight, Broken, Backbeat, Half, Drone };
enum class Tone : uint8_t {
  Sine, Acid, Reese, Growl, Stab, Pad, Bell, Glass, Chirp, Bright, Organ, Noise,
  DubChord, PwmPad, StringPad, Swell, Drone, SoftKey, GarageOrgan, Reed, Pluck, RaveStab, PsySweep, TranceLead
};
enum class Accent : uint8_t { None, Hat, Shaker, Tom, Clap, GhostClap, Bell, Click };
enum class Section : uint8_t { Intro, Main, Variation, Break, Build, Drop, Outro };

enum class HarmonyStyle : uint8_t {
  StaticPedal,    // i - i - i - tension (Psy, Acid Techno, Gabber, Industrial)
  PhrygianDark,   // i - i - bII - i / i - bVI - bVII - bII (Dark Psy, Goa, Neuro, Industrial)
  DubModal,       // 2-chord slow modal (Dub Techno, Minimal, Hypnotic, Hardgroove)
  MinorAnthem,    // 4-chord epic minor (Classic Trance, Full-On, Darkwave, Rave Revival)
  MajorLift,      // 4-chord bright uplifting (Uplifting, Happy Hardcore)
  DorianSoul,     // 4-chord 7th/9th soul (Liquid DnB, Detroit, UKG, 2-Step, Prog Trance)
  GarageMinor,    // 4-chord minor 7th/9th (Future Garage, Speed Garage, Old Skool Rave, Breakbeat HC)
  DnBModal,       // 2-4 bar tense DnB/Jungle/Bassline (Rolling DnB, Jump Up, Jungle, Halftime, UK Bassline)
  AmbientModal,   // Slow Lydian/Minor/Pentatonic drift (Space/Dark/Generative Ambient, Berlin School)
  IdmColor        // Colourful modal/quartal shifts (IDM, Braindance, Polyrhythmic IDM, Clicks & Cuts)
};

enum class DrumKitStyle : uint8_t {
  Club909,        // Techno, Trance, Acid Techno, Rave
  Classic808,     // Acid, Acid House, Detroit, Bleep, Electro
  PsyTight,       // Dark Psy, Full-On, Goa
  DubMinimal,     // Dub Techno, Minimal, Hypnotic
  Hardgroove,     // Hardgroove (dual congas/toms + 909)
  DnBLiquid,      // Liquid DnB, Halftime
  DnBHeavy,       // Rolling DnB, Neurofunk, Jump Up
  JungleBreak,    // Jungle, Breakbeat Hardcore, Old Skool Rave, Acid Breaks
  GarageSwing,    // UKG, 2-Step, Speed Garage, Future Garage, UK Bassline
  HardIndustrial, // Gabber, Industrial Hardcore, Industrial Techno, Electro-Industrial
  IdmMicro,       // IDM, Braindance, Polyrhythmic IDM, Clicks & Cuts
  AmbientSoft,    // Space/Dark/Generative Ambient, Berlin School
  DarkwaveDrum    // Darkwave (dry 80s drum machine)
};

enum class GrooveStyle : uint8_t {
  FourFloor,      // Standard 4/4 club
  PsyKbbb,        // Tight 4/4 kick + psy hats/perc
  DubMinimal,     // Spacious 4/4 + dub hats/rim
  Hardgroove,     // 4/4 + rolling dual-tom/conga shuffle
  DnBRolling,     // Fast 2-step DnB + ghosts + ride/hats
  DnBLiquid,      // Smooth 2-step DnB + shaker + soft ghosts
  DnBNeuro,       // Punchy syncopated DnB + sharp ghosts
  JungleBreak,    // Chopped Amen/Think break + rolls
  Halftime,       // Half-time snare on beat 3 + rapid hats
  Garage2Step,    // Skippy 2-step + rimshots + swung hats
  SpeedGarage,    // 4/4 kick + swung garage hats/shaker
  GabberHard,     // Relentless 4/4 distorted kick + offbeat hats
  Industrial,     // Heavy mechanical 4/4 or broken + metallic clangs
  IdmBroken,      // Asymmetric IDM/Braindance with micro-ratchets
  Polyrhythm,     // Polyrhythmic pulses + accents
  ClicksCuts,     // Micro-clicks and sparse glitch bursts
  AmbientSparse,  // Ultra-sparse textural hits or silence
  DarkwaveBeat    // Driving 80s kick/snare/8th-hat machine
};

enum class BassStyle : uint8_t {
  RollingKbbb,    // 3 sixteenths after every kick (Dark Psy, Full-On, Goa)
  OffbeatBounce,  // Offbeat 8ths / octave bounce (Trance, Uplifting, Happy HC, Rave Techno)
  Acid303,        // 303 bassline with accents, slides, octave jumps
  SubLock,        // Deep sub locked to kick pockets (DnB, Jungle, Halftime, Bleep, Breakbeat HC)
  ReeseMid,       // Mid-bass + sub interplay (Neurofunk, Jump Up, Speed Garage, UK Bassline)
  TechnoPulse,    // Syncopated/rolling techno sub (Warehouse, Hypnotic, Hardgroove, Minimal, Ind Techno)
  FunkSync,       // Melodic syncopated bass (Detroit, UKG, 2-Step, Braindance)
  EighthDrive,    // Driving 8th-note post-punk/synth bass (Darkwave, Electro-Industrial)
  DubSub,         // Deep spacious dub sub
  GabberTail,     // Minimal bass punctuating the 909 kick tail
  DronePedal      // Long sustained ambient/Berlin School pedal
};

enum class LeadStyle : uint8_t {
  MelodicHook,    // Singing 4-bar A-A'-B-C melody (Trance, Uplifting, Darkwave, Happy HC, Detroit)
  ArpSeq,         // Rolling 8th/16th sequence/arp (Classic Trance, Berlin School, Goa, Hypnotic)
  ChordComp,      // Syncopated chord stabs/keys (Liquid DnB, UKG, 2-Step, Acid House, Rave)
  PsyCall,        // Call-and-response resonant/FM zaps (Dark Psy, Full-On)
  BassHook,       // Foreground mid-bass call & response (Jump Up, Neurofunk, Rolling DnB, Halftime)
  DubPoly,        // 3-voice stereo dub chord + tail echo (Dub Techno)
  AcidCounter,    // Sparse counter-stabs over 303 bass (Acid, Acid Breaks, Acid Techno)
  RaveAnthem,     // Punchy rave chord stabs + lead answer (Old Skool Rave, Breakbeat HC, Rave Revival/Techno)
  TechStab,       // Hypnotic/minimal/warehouse stabs & metallic answers
  IndustrialCall, // Angular mechanical riffs & metallic hits
  IdmFrag,        // Delicate asymmetric melodic fragments (IDM, Braindance, Polyrhythmic IDM, Clicks & Cuts)
  AmbientDrift    // Long overlapping modal swells and bells
};

// High-level compositional texture chosen per roll so two rolls of the same style feel like distinct tracks!
enum class PhraseMode : uint8_t {
  Cantabile,      // Few long singing notes with wide breathing room (gate 220..480)
  Syncopated,     // Hooky syncopated riff / tresillo / offbeat phrasing (mixed gates)
  ArpOstinato,    // Driving 8th/16th melodic sequence or pluck arpeggio (short crisp gates)
  CallAndRest,    // Active bar 1 hook -> open bar 2 answered prominently by reply track!
  ChordStab       // Rhythmic chordal hits with melodic top-note movement
};

struct Groove {
  uint16_t kick, snare, hats, perc;
};

struct Line {
  uint32_t rhythm;  // one two-bar cell, bit 0 starts the first bar
  int8_t octave;
  uint16_t gate;
  uint8_t velocity;
  Tone tone;
  const char* degrees;  // relative scale degrees, one per attack, repeated within the cell
};

struct Score {
  Style style;
  uint16_t bpm;
  uint8_t swing;
  ScaleType scale;
  Pulse pulse;
  Groove bars[2];
  Line voices[5];
  const char* harmony;
  uint8_t kickDecay, drumColor;
  Accent accent;
};

struct StyleProfile {
  uint8_t bpmSpan;
  ScaleType altScale;
  HarmonyStyle harmony;
  DrumKitStyle kit;
  GrooveStyle groove;
  BassStyle bass;
  LeadStyle lead;
  bool sidechain;
  bool polymeter;
};

struct AuthoredTake;

struct Composition {
  const AuthoredTake* take = nullptr;
  uint32_t seed = 1;
  uint8_t leadRole = 2;
  uint8_t answerRole = 3;
  uint8_t family = 0;
  uint8_t variant = 0;
  uint8_t variety = kDiceVarietyDefault;

  // High-level track identity — changes the whole musical archetype between rolls!
  uint8_t archetype = 0;       // 0..3 distinct compositional archetype within style
  uint8_t spaceMood = 0;       // 0=balanced, 1=dry/tight, 2=spacious/dubby, 3=gritty/driven
  PhraseMode phraseMode = PhraseMode::Syncopated;
  uint8_t bassMode = 0;        // 0..4 distinct bass texture (offbeat / rolling / sync / sustained / walking)
  uint8_t drumMode = 0;        // 0..4 distinct drum groove archetype
  uint8_t melodyStyle = 0;     // 0..5 interval language (gap-fill / arp / hook-riff / lament / rise / angular)
  uint8_t formPattern = 0;     // 0=AA'BC, 1=ABAC, 2=Seq4, 3=CallRest

  int8_t bpmDelta = 0;
  ScaleType scale = ScaleType::Minor;

  // 4-bar harmonic progression with voice-led chord inversions.
  uint8_t progLen = 4;
  bool slowHarmony = false;
  int8_t progRoot[4] = {};
  uint8_t progChord[4] = {};
  uint8_t progInv[4] = {};

  // Generated unique 16-step melodic motif (scale degrees relative to voice center)
  int8_t motifDeg[16] = {};
  uint8_t motifLen = 8;
  int8_t leadOctShift = 0;     // -12, 0, or +12 within safe vocal range

  // Independent rhythm/groove selectors
  uint8_t kickVar = 0;
  uint8_t snareVar = 0;
  uint8_t hatVar = 0;
  uint8_t openHatVar = 0;
  uint8_t percVar = 0;
  uint8_t ghostVar = 0;
  uint8_t fillVar = 0;

  uint8_t bassVar = 0;
  uint8_t bassTurn = 0;
  uint8_t motifCadence = 0;
  uint8_t answerVar = 0;
  uint8_t auxMode = 0;         // 0..4 role for T5/T6 (sparkle / arp / chord-pad / counter / sparse)
  uint8_t dubProg = 0;
  uint8_t dubRhythm = 0;
  uint8_t songArc = 0;

  // Dynamic style-coherent ensemble: roles 1..5 can swap timbres across concepts!
  Tone voiceTone[5] = {};
  uint8_t timbreVar[kDiceRoles] = {};
  int8_t timbreShade[kDiceRoles] = {};

  // Precomputed 4-bar rhythm masks so every role coordinates even on partial single-track rolls
  uint16_t kickMask[4] = {};
  uint16_t leadMask[4] = {};
  uint16_t answerMask[4] = {};
  uint16_t auxMask[2][4] = {};  // for roles 4 & 5
};

constexpr int kCompositionFamilies = 4;
static_assert(kDiceVariants % kCompositionFamilies == 0);
constexpr int compositionFamily(int take) { return take / (kDiceVariants / kCompositionFamilies); }

const Score* score(Style style);
const StyleProfile& styleProfile(Style style);
Composition composition(const Score& score, uint32_t seed, int take, int variety);
inline Composition composition(const Score& score, int take, int variety) {
  return composition(score, 17321u, take, variety);
}
uint16_t compositionBpm(const Score& score, const Composition& plan);
const char* roleName(const Score& score, int track);
const char* roleName(const Score& score, int track, const Composition& plan);
int kitSize(const Score& score);
void createKit(Instrument& kit, Instrument* instruments, const int8_t* slots, int slotCount,
               const Score& score, const Composition& plan);
void createVoice(Instrument& instrument, TrackCfg& track, const Score& score, int role,
                 const Composition& plan);
void writePart(DicePat& pattern, int role, const Score& score, const DiceOpts& opts,
               Section section, int root, ScaleType scale, uint32_t seed, int take,
               const Composition& composition, bool allowPolymeter = false);
void writeSong(DiceSong& song, const Score& score, DiceForm form, const Composition& composition);
Section sectionOf(DiceForm form, int index);
const char* toneName(Tone tone);
bool isBed(Tone tone);

}  // namespace mt::dice_detail
