#include "dice.h"
#include "dice_score.h"
#include "gen_util.h"
#include "rng.h"
#include "preset_io.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace mt {
namespace {
using namespace dice_detail;
constexpr uint8_t allRoles = (1u << kDiceRoles) - 1;
static_assert(sizeof(DiceSnap) <= sizeof(Project), "Dice draft must fit the project workspace");

uint8_t bit(int track) { return 1u << track; }
uint32_t slotBit(int slot) { return uint32_t(1) << slot; }

Rng takeRng(uint32_t seed, Style style) {
  return Rng(seed ^ 0x13f889f3u ^ static_cast<uint16_t>(style));
}

uint32_t replayableSeed(uint32_t seed, Style style, const DiceOpts& opts) {
  if (opts.seed || opts.variant < kDiceVariants || opts.avoidVariant >= kDiceVariants) return seed;
  uint32_t candidate = seed;
  // Keep the 16-way seed-to-take mapping identical in NEW and FIXED.
  for (int attempt = 0; attempt < kDiceVariants; ++attempt) {
    const int next = takeRng(candidate, style).below(kDiceVariants);
    const bool newComposition = compositionFamily(next) != compositionFamily(opts.avoidVariant);
    if (opts.variety ? newComposition : next != opts.avoidVariant) return candidate;
    candidate = candidate < kDiceSeedMax ? candidate + 1 : 1;
  }
  return seed;
}

void reserveTree(const Project& project, int slot, uint32_t& reserved) {
  if (slot >= kInstruments || (reserved & slotBit(slot))) return;
  reserved |= slotBit(slot);
  const auto& instrument = project.instruments[slot];
  if (instrument.type == InstrType::Kit)
    for (const auto& lane : instrument.kit)
      reserveTree(project, lane.instr, reserved);
}

bool emptyOutside(const Project& project, int role, int replaced) {
  for (int i = replaced; i < kPatterns; ++i)
    for (const auto& step : project.patterns[i].steps[role])
      if (!step.isEmpty()) return false;
  return true;
}

struct PresetBytes : ByteSink {
  uint8_t bytes[kPresetSize];
  bool write(const void* data, size_t size) override {
    if (size != sizeof(bytes)) return false;
    std::memcpy(bytes, data, size);
    return true;
  }
};

bool defaultInstrument(const Instrument& instrument, int slot) {
  if (instrument.type != InstrType::Fm || instrument.machine != uint8_t(FmMachine::Tone)) return false;
  char name[sizeof(Instrument::name)];
  std::snprintf(name, sizeof(name), "INS%d", slot + 1);
  if (std::strcmp(name, instrument.name)) return false;
  Instrument initial{};
  instrSetType(initial, InstrType::Fm);
  fmSetMachine(initial, uint8_t(FmMachine::Tone));
  std::strcpy(initial.name, name);
  PresetBytes expected, actual;
  return savePreset(initial, expected) && savePreset(instrument, actual) &&
         std::memcmp(expected.bytes, actual.bytes, kPresetSize) == 0;
}

struct Slots {
  uint32_t available, used = 0;
  int take(int preferred = kNoInstr) {
    if (preferred < kInstruments && (available & ~used & slotBit(preferred))) {
      used |= slotBit(preferred);
      return preferred;
    }
    for (int slot = kInstruments - 1; slot >= 0; --slot) {
      if (!(available & ~used & slotBit(slot))) continue;
      used |= slotBit(slot);
      return slot;
    }
    return kNoInstr;
  }
};

Slots slotsFor(const Project& project, uint8_t roles) {
  uint32_t reserved = 0, replaceable = 0;
  for (int t = 0; t < kTracks; ++t) {
    const auto& track = project.tracks[t];
    if (track.out != TrackOut::Int) continue;
    if (t < kDiceRoles && (roles & bit(t))) reserveTree(project, track.instr, replaceable);
    else reserveTree(project, track.instr, reserved);
  }
  for (int slot = 0; slot < kInstruments; ++slot) {
    const auto& instrument = project.instruments[slot];
    if (!(replaceable & slotBit(slot)) && instrument.type == InstrType::Kit)
      reserveTree(project, slot, reserved);
    if (defaultInstrument(instrument, slot)) replaceable |= slotBit(slot);
  }
  return {replaceable & ~reserved};
}

bool compatible(const Project& project, const DiceOpts& opts, int role, int count) {
  const bool wantsKit = role == 0;
  if (project.trackIsDrum(role) == wantsKit) return true;
  if (!(opts.layers & kDiceSounds)) return false;
  return emptyOutside(project, role, opts.layers & kDicePattern ? count : 0);
}

struct SoundSlots {
  int roles[kDiceRoles] = {};
  int8_t children[kDiceKitLanes] = {-1, -1, -1, -1, -1, -1};
  int childCount = 0;
};

bool planSoundSlots(const Project& project, const Score& identity, uint8_t roles, SoundSlots& plan) {
  auto slots = slotsFor(project, roles);
  // Claim every active track before choosing children for the KIT.
  for (int role = 0; role < kDiceRoles; ++role) {
    if (!(roles & bit(role))) continue;
    const auto& track = project.tracks[role];
    const int instrument = slots.take(track.out == TrackOut::Int ? track.instr : kNoInstr);
    if (instrument == kNoInstr) return false;
    plan.roles[role] = instrument;
  }
  if (!(roles & bit(0))) return true;
  const auto* previousKit = project.kitOf(0);
  const int want = kitSize(identity);
  plan.childCount = 0;
  for (int lane = 0; lane < want; ++lane) {
    const int pref = (previousKit && lane < kKitLanes) ? previousKit->kit[lane].instr : kNoInstr;
    const int instrument = slots.take(pref);
    if (instrument == kNoInstr) {
      if (lane < kDiceKitMinLanes) return false;
      plan.children[lane] = -1;
      break;
    }
    plan.children[lane] = static_cast<int8_t>(instrument);
    plan.childCount = lane + 1;
  }
  return true;
}

void writeSound(DiceSnap& snap, const TrackCfg& old, const Score& identity, const SoundSlots& slots,
                int role, const Composition& plan, bool clean) {
  const int instrument = slots.roles[role];
  auto& track = snap.parts.tracks[role];
  auto& patch = snap.parts.instruments[instrument];
  TrackCfg mix = clean ? TrackCfg{} : old;
  mix.channel = old.channel;
  if (role == 0) {
    createKit(patch, snap.parts.instruments, slots.children, slots.childCount, identity, plan);
    for (int i = 0; i < slots.childCount; ++i)
      if (slots.children[i] >= 0) snap.instrMask |= slotBit(slots.children[i]);
    if (clean) mix.vol = 96;
  } else createVoice(patch, mix, identity, role, plan);
  if (!clean) { mix.vol = old.vol; mix.pan = old.pan; }
  mix.out = TrackOut::Int;
  mix.instr = instrument;
  std::snprintf(mix.name, sizeof(mix.name), "%s", roleName(identity, role, plan));
  track = mix;
  snap.cfgMask |= bit(role);
  snap.instrMask |= slotBit(instrument);
}

void editExisting(const Step* prior, Step* drafted, int length, DiceChange change, bool kit, uint32_t seed) {
  Rng rng(seed);
  int attacks = 0;
  for (int at = 0; at < length; ++at) attacks += prior[at].hasNote();
  const int budget = attacks ? std::max(1, attacks / 3) : 0;
  int changed = 0;
  for (int at = 0; at < kMaxSteps; ++at) {
    const Step proposed = drafted[at];
    auto& step = drafted[at];
    step = prior[at];
    if (at >= length || changed >= budget || !step.hasNote() || rng.below(3)) continue;
    if (change == DiceChange::Normal && proposed.hasNote() && !kit &&
        !step.find(Fx::TIE) && !step.find(Fx::SLD)) step.note = proposed.note;
    const int adjustment = rng.below(2) ? 5 : -5;
    if (kit) step.note = std::clamp(int(step.note) + adjustment, 1, 127);
    else step.vel = std::clamp((step.vel ? int(step.vel) : 100) + adjustment, 1, 127);
    ++changed;
  }
}

int patternLength(const DiceOpts& opts) {
  if (opts.len == 16 || opts.len == 32 || opts.len == 64 || opts.len == 128) return opts.len;
  return 64;
}

struct MidiPart {
  DiceRole role;
  uint8_t track;
  uint8_t center;
};
struct MidiSourceStyle {
  Style style;
  int family, recipe;
  MidiPart primary, harmony;
  bool explicitMatch;
};

constexpr MidiSourceStyle midiStyles[] = {
    {Style::LiquidDnb, 3, 0, {DiceRole::Lead, 2, 64}, {DiceRole::Chords, 5, 56}, false},
    {Style::MinimalTechno, 1, 2, {DiceRole::Chords, 4, 54}, {}, false},
    {Style::Darkwave, 8, 1, {DiceRole::Lead, 2, 61}, {}, false},
    {Style::JumpUp, 3, 1, {DiceRole::Bass, 2, 43}, {}, true},
    {Style::DarkPsy, 2, 2, {DiceRole::Lead, 2, 60}, {}, true},
    {Style::FullOn, 2, 1, {DiceRole::Lead, 2, 65}, {}, true},
    {Style::Goa, 2, 3, {DiceRole::Lead, 2, 60}, {}, true},
    {Style::DubTechno, 1, 1, {DiceRole::Chords, 2, 57}, {}, true},
    {Style::UkGarage, 4, 1, {DiceRole::Bass, 1, 39}, {}, true},
    {Style::Style2StepGarage, 4, 1, {DiceRole::Bass, 1, 39}, {}, true},
    {Style::OldSkoolRave, 4, 0, {DiceRole::Chords, 2, 57}, {}, true},
};

struct MidiPlan {
  const MidiSourceStyle* source = nullptr;
  bool paired = false;
  bool hatsOnly = false;
};

void registerPhrase(DicePhrase& phrase, int root, int center) {
  int low = 127, high = 0;
  for (unsigned i = 0; i < phrase.count; ++i) {
    low = std::min(low, int(phrase.events[i].note));
    high = std::max(high, int(phrase.events[i].note));
  }
  const int transpose = root - phrase.root;
  int octave = 0, distance = 128;
  for (int offset = -72; offset <= 72; offset += 12) {
    if (low + offset + transpose < 0 || high + offset + transpose > 127 ||
        low + offset < 0 || high + offset > 127) continue;
    const int error = std::abs((low + high) / 2 + offset + transpose - center);
    if (error < distance) { octave = offset; distance = error; }
  }
  for (unsigned i = 0; i < phrase.count; ++i) phrase.events[i].note += octave;
}

bool loadPhrase(const DicePhraseSource& library, const MidiSourceStyle& style, const MidiPart& part,
                const char* label, uint32_t seed, uint8_t root, DicePhrase& out) {
  if (!library.pickNamed(style.family, style.recipe, part.role, label, seed, out) ||
      !out.count || out.count > kDiceMidiEvents || !out.bars || out.bars > 8 || out.root > 11) return false;
  if (part.role != DiceRole::Drums) registerPhrase(out, root, part.center);
  return true;
}

MidiPlan selectMidi(const DicePhraseSource* library, Style style, const DiceOpts& opts, uint32_t seed,
                    uint8_t root, int steps, DicePhrase (&scratch)[2]) {
  if (!library) return {};
  const char* primary = opts.midiPrimary && *opts.midiPrimary ? opts.midiPrimary : nullptr;
  const char* harmony = opts.midiHarmony && *opts.midiHarmony ? opts.midiHarmony : nullptr;
  for (const auto& source : midiStyles) {
    if (source.style != style) continue;
    if (source.explicitMatch && !primary) return {};
    if (!loadPhrase(*library, source, source.primary, primary, seed, root, scratch[0])) {
      constexpr MidiPart hats{DiceRole::Drums, 0, 0};
      if (style == Style::JumpUp && primary &&
          loadPhrase(*library, source, hats, primary, seed, root, scratch[0])) {
        for (int i = 0; i < scratch[0].count; ++i)
          if (scratch[0].events[i].lane == 2) return {&source, false, true};
      }
      return {};
    }
    if (scratch[0].events[0].tick >= steps * ticksPerStep(Resolution::Sixteenth)) return {};
    const bool paired = primary && harmony && source.harmony.track &&
                        loadPhrase(*library, source, source.harmony, harmony, seed, root, scratch[1]) &&
                        scratch[0].root == scratch[1].root;
    return {&source, paired};
  }
  return {};
}

const MidiPart* importedPart(const MidiPlan& plan, int role) {
  if (role == plan.source->primary.track) return &plan.source->primary;
  if (plan.paired && role == plan.source->harmony.track) return &plan.source->harmony;
  return nullptr;
}

bool midiPhraseInSection(DiceRole role, Section section, bool paired) {
  if (section == Section::Main || section == Section::Drop) return true;
  if (section == Section::Variation) return !paired || role == DiceRole::Chords;
  return role == DiceRole::Chords;
}

DicePhraseResult renderMidiPart(const MidiPlan& plan, const MidiPart& part, const DicePhrase (&phrase)[2],
                               DicePat& pattern, int role, uint8_t root, Section section) {
  if (!midiPhraseInSection(part.role, section, plan.paired)) return {};
  const auto& source = &part == &plan.source->primary ? phrase[0] : phrase[1];
  int length = pattern.length;
  if (plan.paired && part.role != DiceRole::Chords)
    length = std::min(length, std::min(phrase[0].bars, phrase[1].bars) * 384 / ticksPerStep(pattern.res));
  auto* row = pattern.steps[role];
  const auto result = diceWritePhrase(source, part.role, row, length, pattern.res,
                                      root, ScaleType::Chromatic, nullptr, true);
  if (plan.source->style == Style::DubTechno && (section == Section::Variation || section == Section::Drop))
    for (int at = length - 1; at >= 0; --at)
      if (row[at].hasNote()) { putFx(row[at], Fx::DLY, 86); break; }
  return result;
}

DicePhraseResult applyMidiHats(const DicePhrase& phrase, DicePat& pattern) {
  constexpr int hat = 2;
  auto* row = pattern.steps[0];
  const int quantum = ticksPerStep(pattern.res);
  const int span = phrase.bars * 4 * kPpqn;
  DicePhraseResult result;
  for (int at = 0; at < pattern.length; ++at) {
    if (!row[at].hasNote() || !laneOn(row[at], hat)) continue;
    setLane(row[at], hat, false);
    if (!laneMask(row[at])) row[at] = Step{};
  }
  for (int offset = 0; offset < pattern.length * quantum; offset += span) {
    for (int i = 0; i < phrase.count; ++i) {
      const auto& event = phrase.events[i];
      if (event.lane != hat) continue;
      const int tick = event.tick + offset, at = (tick + quantum / 2) / quantum;
      if (at >= pattern.length) continue;
      auto& step = row[at];
      const int nudge = (tick - at * quantum) * 100 / quantum;
      if (!step.hasNote()) {
        step.note = event.vel;
        if (nudge) putFx(step, Fx::NDG, static_cast<uint8_t>(static_cast<int8_t>(nudge)));
      } else {
        result.approximate |= step.note != event.vel || nudge != 0;
      }
      setLane(step, hat, true);
      result.changed = true;
    }
  }
  return result;
}

void supportMidiHarmony(DicePat& pattern, int role, int bassLength, int tonic) {
  const auto* harmony = role >= 0 ? pattern.steps[role] : nullptr;
  auto* bass = pattern.steps[1];
  int chord = tonic;
  for (int step = 0; step < bassLength; ++step) {
    if (harmony && harmony[step].hasNote()) chord = harmony[step].note;
    if (!bass[step].hasNote()) continue;
    const int interval = (chord - bass[step].note + 144 + 6) % 12 - 6;
    bass[step].note = std::clamp(int(bass[step].note) + interval, 0, 127);
  }
}

void swapBytes(void* a, void* b, size_t n) {
  uint8_t* x = static_cast<uint8_t*>(a);
  uint8_t* y = static_cast<uint8_t*>(b);
  for (size_t i = 0; i < n; ++i) {
    const uint8_t t = x[i];
    x[i] = y[i];
    y[i] = t;
  }
}
#define SWAP(a, b) swapBytes(&(a), &(b), sizeof(a))

void swapWritten(Project& p, DiceSnap& s, uint16_t bpm) {
  DiceParts& d = s.parts;
  if ((s.layers & kDicePattern) && s.namePatterns)
    for (int i = 0; i < s.patCount; ++i) SWAP(p.patterns[s.first + i].name, d.pats[i].name);
  if (s.layers & kDiceTempo) {
    p.bpm = d.bpm;
    d.bpm = bpm;
    SWAP(p.scaleRoot, d.scaleRoot);
    SWAP(p.scaleType, d.scaleType);
  }
  for (int k = 0; k < kDiceRoles; ++k) {
    const int t = kDiceTrack[k];
    if (s.cfgMask & (1u << k)) {
      SWAP(p.tracks[t], d.tracks[k]);
      SWAP(p.tracks[t].mute, d.tracks[k].mute);
      SWAP(p.tracks[t].solo, d.tracks[k].solo);
    }
    if (s.muteMask & (1u << k)) SWAP(p.tracks[t].mute, d.tracks[k].mute);
    if (s.patMask & (1u << k)) {
      for (int i = 0; i < s.patCount; ++i) {
        Pattern& pt = p.patterns[s.first + i];
        DicePat& dp = d.pats[i];
        SWAP(pt.steps[t], dp.steps[k]);
        SWAP(pt.trackLen[t], dp.trackLen[k]);
        SWAP(pt.trackSpeed[t], dp.trackSpeed[k]);
      }
      SWAP(p.gen[t], d.gen[k]);
      SWAP(p.var[t], d.var[k]);
    }
  }
  if ((s.layers & kDicePattern) && !s.preserveHeaders)
    for (int i = 0; i < s.patCount; ++i) {
      Pattern& pt = p.patterns[s.first + i];
      DicePat& dp = d.pats[i];
      SWAP(pt.length, dp.length);
      SWAP(pt.res, dp.res);
      SWAP(pt.swing, dp.swing);
      SWAP(pt.groove, dp.groove);
    }
  for (int i = 0; i < kInstruments; ++i)
    if (s.instrMask & (1u << i)) SWAP(p.instruments[i], d.instruments[i]);
  if (s.layers & kDiceSong) {
    DiceSong& g = d.song;
    SWAP(p.song, g.song);
    SWAP(p.songMute, g.songMute);
    SWAP(p.songLen, g.songLen);
    SWAP(p.songFol, g.songFol);
    SWAP(p.songTrn, g.songTrn);
    SWAP(p.songBpm, g.songBpm);
  }
}

}  // namespace

int dicePatternCount(const DiceOpts& opts) {
  return opts.form == DiceForm::Arrange && opts.change == DiceChange::Wild &&
    (opts.targetMask & allRoles) == allRoles && !(opts.lockMask & allRoles) &&
    (opts.layers & kDicePattern) ? kDiceMaxPats : kDicePats;
}
int diceFirstPattern(int, int) { return 0; }
uint16_t diceOverwrites(const Project& p, int, int count) {
  uint16_t mask = 0;
  for (int i = 0; i < std::clamp(count, 1, kDiceMaxPats); ++i)
    if (!p.patterns[i].isEmpty()) mask |= uint16_t(1) << i;
  return mask;
}

DiceResult diceDraft(const Project& p, const DiceOpts& requested, int, uint32_t seed, DiceSnap& snap,
                     uint16_t bpm, const DicePhraseSource* library) {
  DiceOpts opts = requested;
  DiceResult result;
  result.seed = seed = opts.seed ? opts.seed : seed;
  snap.drafted = 0;
  const auto* identity = score(diceStyleKey(opts.genre, opts.style));
  if (!identity) return result;
  result.seed = seed = replayableSeed(seed, identity->style, opts);
  if (opts.form > DiceForm::Arrange) opts.form = DiceForm::Develop;
  if (!(opts.layers & kDicePattern) || opts.change > DiceChange::Wild) opts.change = DiceChange::Wild;
  if ((opts.layers & kDiceAll) == kDiceTempo) {
    opts.targetMask = allRoles;
    opts.lockMask = 0;
  }
  const uint8_t active = opts.targetMask & ~opts.lockMask & allRoles;
  const bool full = active == allRoles && opts.change == DiceChange::Wild;
  uint8_t layers = opts.layers & (kDiceAll | kDiceSong);
  if (!full) layers &= ~(kDiceTempo | kDiceSong);
  if (!(layers & kDicePattern)) layers &= ~kDiceSong;
  if (opts.change != DiceChange::Wild) layers &= ~kDiceSounds;
  if (!active || !layers) return result;
  result.genre = opts.genre;
  result.style = opts.style;
  Rng taking = takeRng(seed, identity->style);
  result.variant = opts.variant < kDiceVariants ? opts.variant : taking.below(kDiceVariants);
  const auto authored = composition(*identity, seed, result.variant, opts.variety);
  const int count = dicePatternCount(opts);
  uint8_t writable = active;
  if (layers & (kDicePattern | kDiceSounds)) {
    for (int role = 0; role < kDiceRoles; ++role) {
      if (!(active & bit(role))) continue;
      if (opts.change != DiceChange::Wild || compatible(p, opts, role, count)) continue;
      writable &= ~bit(role);
    }
  }
  result.missingMask = active & ~writable;
  if (result.missingMask) layers &= ~(kDiceTempo | kDiceSong);
  if (!writable || !layers) return result;

  const uint8_t soundRoles = layers & kDiceSounds ? writable : 0;
  SoundSlots slots;
  if (soundRoles && !planSoundSlots(p, *identity, soundRoles, slots)) {
    result.missingMask = active;
    return result;
  }

  snap.layers = 0;
  snap.preserveHeaders = !full || result.missingMask;
  snap.namePatterns = !snap.preserveHeaders && (layers & kDicePattern);
  snap.first = 0;
  snap.patCount = count;
  snap.cfgMask = snap.patMask = snap.muteMask = 0;
  snap.instrMask = 0;
  auto& draft = snap.parts;
  draft.bpm = (layers & kDiceTempo) ? compositionBpm(*identity, authored) : (bpm ? bpm : p.bpm);
  draft.scaleRoot = p.scaleRoot;
  draft.scaleType = p.scaleType;
  if ((layers & kDiceTempo) && !opts.keepKey) {
    // Rich musical key selection centered in the strongest club/sub-bass octave (D..B).
    constexpr int tonics[] = {2, 5, 7, 9, 4, 0, 10, 3, 8, 11};
    const bool pinDubD = identity->style == Style::DubTechno && (opts.variant == 0 || opts.variety == 0);
    draft.scaleRoot = opts.root >= 0 && opts.root < 12 ? opts.root :
      pinDubD ? 2 : tonics[taking.below(sizeof(tonics) / sizeof(tonics[0]))];
    draft.scaleType = uint8_t(authored.scale);
  }
  for (int role = 0; role < kDiceRoles; ++role) {
    draft.tracks[role] = p.tracks[role];
    draft.gen[role] = p.gen[role];
    draft.var[role] = p.var[role];
    if (!(writable & bit(role))) continue;
    if (soundRoles & bit(role))
      writeSound(snap, p.tracks[role], *identity, slots, role, authored, opts.clean);
    if (!(layers & kDicePattern)) continue;
    snap.patMask |= bit(role);
    if (opts.change == DiceChange::Wild) {
      snap.muteMask |= bit(role);
      draft.tracks[role].mute = false;
      draft.gen[role].mode = 0;
      draft.var[role].mode = 0;
    }
  }
  const auto midi = full && !result.missingMask && snap.patMask ?
      selectMidi(library, identity->style, opts, seed, draft.scaleRoot, patternLength(opts), snap.midi) :
      MidiPlan{};
  constexpr const char* names[][6] = {
      {"MAIN", "FILL", "BREAK", "DROP"}, {"INTRO", "MAIN", "VAR", "OUTRO"},
      {"INTRO", "MAIN", "BREAK", "BUILD", "DROP", "OUTRO"}};
  const bool allowPolymeter = !snap.preserveHeaders && !midi.source;
  for (int index = 0; index < count && snap.patMask; ++index) {
    auto& pattern = draft.pats[index];
    const auto& prior = p.patterns[index];
    std::snprintf(pattern.name, sizeof(pattern.name), "%s",
                  snap.namePatterns ? names[static_cast<int>(opts.form)][index] : prior.name);
    pattern.length = snap.preserveHeaders ? prior.length : patternLength(opts);
    pattern.res = snap.preserveHeaders ? prior.res : Resolution::Sixteenth;
    pattern.swing = snap.preserveHeaders ? prior.swing :
        std::clamp(50 + (int(identity->swing) - 50) * int(opts.groove) / 35, 50, 75);
    pattern.groove = snap.preserveHeaders ? prior.groove : 0;
    const auto section = snap.namePatterns ? sectionOf(opts.form, index) : Section::Main;
    for (int role = 0; role < kDiceRoles; ++role) {
      if (!(snap.patMask & bit(role))) continue;
      pattern.trackLen[role] = snap.preserveHeaders ? prior.trackLen[role] : 0;
      pattern.trackSpeed[role] = snap.preserveHeaders ? prior.trackSpeed[role] : 0;
      auto* row = pattern.steps[role];
      std::fill_n(row, kMaxSteps, Step{});
      const int length = pattern.trackLen[role] ? pattern.trackLen[role] : pattern.length;
      const int patternSteps = pattern.length;
      pattern.length = length;
      const auto salt = seed ^ (uint32_t(index) * 0x45d9f3bu);
      const auto* imported = midi.source && !midi.hatsOnly ? importedPart(midi, role) : nullptr;
      if (imported) {
        const auto applied = renderMidiPart(midi, *imported, snap.midi, pattern, role, draft.scaleRoot, section);
        if (applied.changed) result.midiMask |= bit(role);
        if (applied.approximate) result.midiApproxMask |= bit(role);
      } else if (!midi.source || midi.hatsOnly || role < 2) {
        writePart(pattern, role, *identity, opts, section, draft.scaleRoot, ScaleType(draft.scaleType),
                  salt, result.variant, authored, allowPolymeter);
      }
      pattern.length = patternSteps;
      if (opts.change != DiceChange::Wild)
        editExisting(prior.steps[role], row, length, opts.change, p.trackIsDrum(role), salt + role);
    }
    if (midi.hatsOnly && (section == Section::Main || section == Section::Variation || section == Section::Drop)) {
      const auto applied = applyMidiHats(snap.midi[0], pattern);
      if (applied.changed) result.midiMask |= bit(0);
      if (applied.approximate) result.midiApproxMask |= bit(0);
    } else if (midi.source && !midi.hatsOnly && identity->style != Style::DarkPsy &&
               midi.source->primary.track != 1) {
      const auto& driver = midi.paired ? midi.source->harmony : midi.source->primary;
      const int harmony = driver.role == DiceRole::Lead ? -1 : driver.track;
      supportMidiHarmony(pattern, harmony, pattern.trackLen[1] ? pattern.trackLen[1] : pattern.length,
                         draft.scaleRoot);
    }
  }
  if (layers & kDiceSong) {
    writeSong(draft.song, *identity, opts.form, authored);
    for (int slot = 0; slot < draft.song.songLen; ++slot)
      draft.song.songMute[slot] &= ~result.midiMask;
  }
  if (!snap.cfgMask) layers &= ~kDiceSounds;
  if (!snap.patMask) layers &= ~(kDicePattern | kDiceSong);
  snap.drafted = layers;
  result.written = snap.cfgMask | snap.patMask | snap.muteMask;
  return result;
}

uint8_t diceApply(Project& p, DiceSnap& snap, uint16_t bpm) {
  if (!snap.drafted) return 0;
  snap.layers = snap.drafted;
  snap.drafted = 0;
  swapWritten(p, snap, bpm ? bpm : p.bpm);
  return snap.layers;
}
DiceResult diceRoll(Project& p, const DiceOpts& opts, int edit, uint32_t seed, DiceSnap& snap, uint16_t bpm,
                    const DicePhraseSource* library) {
  const auto result = diceDraft(p, opts, edit, seed, snap, bpm, library);
  diceApply(p, snap, bpm);
  return result;
}
uint8_t diceUndo(Project& p, DiceSnap& snap, uint16_t bpm) {
  const uint8_t layers = snap.layers;
  if (!layers) return 0;
  swapWritten(p, snap, bpm ? bpm : p.bpm);
  snap.layers = 0;
  snap.cfgMask = snap.patMask = snap.muteMask = 0;
  snap.instrMask = 0;
  return layers;
}
}  // namespace mt
