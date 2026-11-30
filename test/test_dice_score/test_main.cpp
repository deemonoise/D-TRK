#include <unity.h>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include "dice.h"
#include "dice_score.h"
#include "../../src/ui/dice_dialog_state.h"

using namespace mt;
static Project project;
static DiceSnap scratch;

void setUp() { project.reset(); }
void tearDown() {}

DiceOpts select(const char* style) {
  ui::dice_dialog::Prefs prefs;
  for (int group = 0; group < diceGenreCount(); ++group)
    for (int index = 0; index < diceStyleCount(group); ++index)
      if (std::strcmp(diceStyleName(group, index), style) == 0) {
        prefs.genre = group;
        prefs.style = index;
        return ui::dice_dialog::options(prefs);
      }
  TEST_FAIL_MESSAGE("Style missing from menu");
  return {};
}

void test_menu_exposes_the_exact_ten_groups_and_forty_six_styles() {
  const int expected[] = {4, 6, 6, 6, 4, 4, 4, 3, 5, 4};
  TEST_ASSERT_EQUAL(10, diceGenreCount());
  for (int i = 0; i < 10; ++i) TEST_ASSERT_EQUAL(expected[i], diceStyleCount(i));
  TEST_ASSERT_EQUAL_STRING("Drum & Bass", diceGenreName(2));
  TEST_ASSERT_EQUAL_STRING("Dark Psy", diceStyleName(3, 4));
  TEST_ASSERT_EQUAL_STRING("Rave Techno", diceStyleName(9, 3));
}

void test_dark_psy_keeps_kbbb_in_the_default_main() {
  const auto opts = select("Dark Psy");
  TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, 17321, scratch).written);
  TEST_ASSERT_INT_WITHIN(4, 150, project.bpm);
  const auto& main = project.patterns[1];
  TEST_ASSERT_GREATER_OR_EQUAL(64, main.length);
  TEST_ASSERT_NOT_NULL(project.kitOf(0));
  for (int at = 0; at < main.length; at += 4) {
    TEST_ASSERT_TRUE(main.steps[0][at].hasNote());
    TEST_ASSERT_TRUE(laneOn(main.steps[0][at], 0));
    TEST_ASSERT_FALSE(main.steps[1][at].hasNote());
    for (int j = 1; j <= 3; ++j) TEST_ASSERT_TRUE(main.steps[1][at + j].hasNote());
  }
}

void test_dub_chord_sends_echo_and_jump_up_keeps_the_backbeat() {
  TEST_ASSERT_EQUAL(63, diceRoll(project, select("Dub Techno"), 0, 17321, scratch).written);
  const auto& dub = project.patterns[1];
  int stabs = 0;
  for (int at = 0; at < dub.length; ++at) stabs += dub.steps[2][at].hasNote();
  TEST_ASSERT_GREATER_OR_EQUAL(2, stabs);
  TEST_ASSERT_LESS_OR_EQUAL(dub.length / 8, stabs);
  TEST_ASSERT_EQUAL_UINT8(0, project.instruments[project.tracks[2].instr].send);
  project.reset();
  TEST_ASSERT_EQUAL(63, diceRoll(project, select("Jump Up"), 0, 17321, scratch).written);
  const auto& jump = project.patterns[1];
  TEST_ASSERT_INT_WITHIN(4, 172, project.bpm);
  for (int at = 4; at < jump.length; at += 8) TEST_ASSERT_TRUE(laneOn(jump.steps[0][at], 1));
}

void test_liquid_dnb_has_warm_keys_and_a_held_modulated_chord() {
  TEST_ASSERT_EQUAL(63, diceRoll(project, select("Liquid DnB"), 0, 17321, scratch).written);
  const auto& keys = project.instruments[project.tracks[2].instr];
  const auto& pad = project.instruments[project.tracks[5].instr];
  TEST_ASSERT_EQUAL_INT(InstrType::Fm, keys.type);
  TEST_ASSERT_LESS_THAN_UINT8(75, keys.cutoff);
  TEST_ASSERT_EQUAL_UINT8(0, keys.send);
  TEST_ASSERT_EQUAL_INT(InstrType::Synth, pad.type);
  TEST_ASSERT_GREATER_THAN_UINT8(70, pad.attack);
  TEST_ASSERT_EQUAL_UINT8(uint8_t(SynOsc::Square), pad.synOsc[0]);
  TEST_ASSERT_EQUAL_UINT8(uint8_t(LfoDest::Dec), pad.lfoDest);
  bool heldChord = false;
  const auto& main = project.patterns[1];
  for (int at = 0; at < main.length; ++at) {
    const auto& step = main.steps[5][at];
    const auto* gate = step.find(Fx::GAT);
    const auto* chord = step.find(Fx::CHD);
    heldChord |= step.hasNote() && gate && gatePercent(gate->val) >= 700 && chord &&
                 (chord->val == kChordSeventh || chord->val == kChordNinth);
  }
  TEST_ASSERT_TRUE(heldChord);
}

void test_extra_percussion_is_selected_by_style() {
  TEST_ASSERT_EQUAL(63, diceRoll(project, select("Dub Techno"), 0, 17321, scratch).written);
  const auto* kit = project.kitOf(0);
  TEST_ASSERT_NOT_NULL(kit);
  const auto& percussion = project.instruments[kit->kit[3].instr];
  TEST_ASSERT_NOT_EQUAL(uint8_t(DrumMachine::Rsx), percussion.machine);
  TEST_ASSERT_LESS_THAN_UINT8(60, kit->kit[3].vol);
  project.reset();
  TEST_ASSERT_EQUAL(63, diceRoll(project, select("Clicks & Cuts"), 0, 17321, scratch).written);
  kit = project.kitOf(0);
  TEST_ASSERT_NOT_NULL(kit);
  TEST_ASSERT_EQUAL_UINT8(uint8_t(DrumMachine::Rsx), project.instruments[kit->kit[3].instr].machine);
}

std::string relativeCell(const Pattern& pattern, int role, int from) {
  std::string cell;
  int tonic = -1;
  for (int at = from; at < from + 32; ++at) {
    const auto& event = pattern.steps[role][at];
    if (!event.hasNote()) {
      cell += '\0';
      continue;
    }
    if (tonic < 0) tonic = event.note;
    cell += char(event.note - tonic + 128);
  }
  return cell;
}

void test_seeds_choose_different_motifs_at_the_same_tonic() {
  const struct { const char* name; int role; } cases[] = {
      {"Liquid DnB", 2}, {"Full-On", 2}, {"Detroit Techno", 2}, {"UK Garage", 2},
      {"Dark Psy", 2}, {"Dub Techno", 2}, {"Jump Up", 2}, {"Space Ambient", 2},
      {"Rolling DnB", 3}, {"Neurofunk", 3}, {"Halftime DnB", 3}, {"Dark Ambient", 3}};
  for (const auto& style : cases) {
    auto opts = select(style.name);
    opts.root = 5;
    std::set<std::string> takes;
    for (uint32_t seed = 1; seed <= 32; ++seed) {
      project.reset();
      TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, seed, scratch).written);
      TEST_ASSERT_EQUAL(5, project.scaleRoot);
      takes.insert(relativeCell(project.patterns[1], style.role, 0));
    }
    TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(4, takes.size(), style.name);
  }
}

void test_four_takes_have_a_different_opening_hook_and_song_arc() {
  for (const char* name : {"Dark Psy", "Dub Techno", "Jump Up", "Liquid DnB"}) {
    auto opts = select(name);
    opts.root = 2;
    std::set<std::string> openings, arrangements;
    for (uint8_t take : {0, 4, 8, 12}) {
      project.reset();
      opts.variant = take;
      TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, 17321, scratch).written);
      const auto& main = project.patterns[1];
      openings.insert(relativeCell(main, 2, 0).substr(0, 16));
      std::string arrangement;
      for (int slot = 0; slot < project.songLen; ++slot) {
        TEST_ASSERT_LESS_THAN(dicePatternCount(opts), project.song[slot]);
        TEST_ASSERT_EQUAL(0, project.songMute[slot] & 3);
        arrangement += char(project.song[slot]);
        arrangement += char(project.songMute[slot] & 0x3f);
      }
      arrangements.insert(arrangement);
    }
    TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(3, openings.size(), name);
    TEST_ASSERT_EQUAL_MESSAGE(4, arrangements.size(), name);
  }
}

void test_new_seed_skips_the_previous_composition_family() {
  const auto base = select("Liquid DnB");
  for (uint32_t seed : {17321u, kDiceSeedMax}) {
    auto opts = base;
    project.reset();
    const auto first = diceDraft(project, opts, 0, seed, scratch);
    opts.avoidVariant = first.variant ^ 1;  // different TAKE, same composition family
    const auto next = diceRoll(project, opts, 0, seed, scratch);
    TEST_ASSERT_NOT_EQUAL(first.variant / 4, next.variant / 4);
    TEST_ASSERT_NOT_EQUAL(seed, next.seed);
    const auto opening = relativeCell(project.patterns[1], 2, 0);
    opts.seed = next.seed;
    project.reset();
    const auto replay = diceRoll(project, opts, 0, 1, scratch);
    TEST_ASSERT_EQUAL(next.variant, replay.variant);
    TEST_ASSERT_TRUE(opening == relativeCell(project.patterns[1], 2, 0));
  }
}

void test_drum_phrases_vary_while_style_anchors_hold() {
  for (const char* name : {"Dark Psy", "Dub Techno", "Jump Up", "Liquid DnB", "Jungle", "UK Garage", "Gabber"}) {
    auto opts = select(name);
    const bool fourFloor = !std::strcmp(name, "Dark Psy") || !std::strcmp(name, "Dub Techno") ||
                           !std::strcmp(name, "UK Garage") || !std::strcmp(name, "Gabber");
    const bool backbeat = !std::strcmp(name, "Jump Up") || !std::strcmp(name, "Liquid DnB") ||
                          !std::strcmp(name, "Jungle") || !std::strcmp(name, "UK Garage");
    std::set<std::string> grooves;
    for (uint32_t seed : {101u, 202u, 303u, 404u, 505u, 606u}) {
      project.reset();
      TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, seed, scratch).written);
      std::string groove;
      const auto& main = project.patterns[1];
      for (int at = 0; at < 32; ++at) {
        const auto lanes = laneMask(main.steps[0][at]);
        if (fourFloor && at % 4 == 0) TEST_ASSERT_TRUE_MESSAGE((lanes & 1) != 0, name);
        if (backbeat && (at % 8 == 4)) TEST_ASSERT_TRUE_MESSAGE((lanes & 2) != 0, name);
        if (!fourFloor && at % 16 == 0) TEST_ASSERT_TRUE_MESSAGE((lanes & 1) != 0, name);
        groove += char(lanes & 0x3f);
      }
      grooves.insert(groove);
    }
    TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(4, grooves.size(), name);
  }
}

void test_every_composition_has_a_foreground_at_all_pattern_lengths() {
  using namespace mt::dice_detail;
  for (int group = 0; group < diceGenreCount(); ++group)
    for (int style = 0; style < diceStyleCount(group); ++style) {
      const char* name = diceStyleName(group, style);
      auto opts = select(name);
      const auto* identity = score(diceStyleKey(group, style));
      TEST_ASSERT_NOT_NULL(identity);
      for (uint8_t take : {0, 4, 8, 12}) {
        opts.variant = take;
        const int role = composition(*identity, take, opts.variety).leadRole;
        for (auto form : {DiceForm::Classic, DiceForm::Develop, DiceForm::Arrange})
          for (uint8_t length : {16, 32, 64, 128}) {
            project.reset();
            opts.form = form;
            opts.len = length;
            TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, 17321, scratch).written);
            bool present = false;
            const auto& main = project.patterns[form == DiceForm::Classic ? 0 : 1];
            for (int at = 0; at < main.length; ++at) present |= main.steps[role][at].hasNote();
            TEST_ASSERT_TRUE_MESSAGE(present, name);
            for (int slot = 0; slot < project.songLen; ++slot)
              TEST_ASSERT_LESS_THAN(dicePatternCount(opts), project.song[slot]);
          }
      }
    }
}

void test_answer_voice_uses_a_gap_in_the_foreground() {
  for (const char* style : {"Liquid DnB", "Full-On", "UK Garage", "Goa", "Rave Techno"}) {
    const auto opts = select(style);
    for (uint32_t seed : {17321u, 60839u}) {
      project.reset();
      TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, seed, scratch).written);
      const auto& main = project.patterns[1];
      int replies = 0;
      for (int at = 0; at < main.length; ++at) {
        if (!main.steps[3][at].hasNote()) continue;
        TEST_ASSERT_FALSE_MESSAGE(main.steps[2][at].hasNote(), style);
        ++replies;
      }
      TEST_ASSERT_GREATER_THAN_MESSAGE(0, replies, style);
    }
  }
}

void test_phrase_repeats_in_main_and_reuses_beginning_in_answer() {
  auto opts = select("Dark Psy");
  opts.root = 5;
  opts.len = 64;
  opts.variety = 0;
  TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, 17321, scratch).written);
  const auto& main = project.patterns[1];
  TEST_ASSERT_TRUE(relativeCell(main, 3, 0) == relativeCell(main, 3, 32));

  auto liquid = select("Liquid DnB");
  liquid.root = 5;
  liquid.len = 64;
  project.reset();
  TEST_ASSERT_EQUAL(63, diceRoll(project, liquid, 0, 17321, scratch).written);
  const auto& question = project.patterns[1];
  const auto& answer = project.patterns[2];
  TEST_ASSERT_TRUE(relativeCell(question, 2, 0).substr(0, 8) == relativeCell(answer, 2, 0).substr(0, 8));
  TEST_ASSERT_TRUE(relativeCell(question, 2, 0) != relativeCell(answer, 2, 0));
}

void test_partial_foreground_roll_uses_the_same_phrase_in_main() {
  auto opts = select("Liquid DnB");
  opts.root = 5;
  constexpr uint32_t seed = 17321;
  TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, seed, scratch).written);
  const auto phrase = relativeCell(project.patterns[1], 2, 0);
  opts.targetMask = 1u << 2;
  opts.layers = kDicePattern;
  TEST_ASSERT_EQUAL(1u << 2, diceRoll(project, opts, 0, seed, scratch).written);
  TEST_ASSERT_TRUE(phrase == relativeCell(project.patterns[1], 2, 0));
}

void test_every_menu_style_rolls_through_normal_all_and_orders_native_patterns() {
  std::set<uint16_t> ids;
  for (int group = 0; group < diceGenreCount(); ++group) {
    for (int style = 0; style < diceStyleCount(group); ++style) {
      const char* name = diceStyleName(group, style);
      TEST_ASSERT_TRUE_MESSAGE(ids.insert(uint16_t(diceStyleKey(group, style))).second, name);
      for (uint32_t seed : {17321u, 60839u}) {
        project.reset();
        const auto options = select(name);
        const auto result = diceDraft(project, options, 0, seed, scratch);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(63, result.written, name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, result.missingMask, name);
        TEST_ASSERT_EQUAL_UINT16(120, project.bpm);
        TEST_ASSERT_EQUAL(kDiceAll | kDiceSong, diceApply(project, scratch));
        TEST_ASSERT_GREATER_OR_EQUAL(7, project.songLen);
        for (int slot = 0; slot < project.songLen; ++slot)
          TEST_ASSERT_LESS_THAN(dicePatternCount(options), project.song[slot]);
        for (int role = 1; role < kDiceRoles; ++role) {
          int attacks = 0;
          const auto& main = project.patterns[1];
          for (int at = 0; at < main.length; ++at) attacks += main.steps[role][at].hasNote();
          TEST_ASSERT_GREATER_THAN_MESSAGE(0, attacks, name);
        }
        TEST_ASSERT_EQUAL(kDiceAll | kDiceSong, diceUndo(project, scratch));
        TEST_ASSERT_EQUAL_UINT16(120, project.bpm);
      }
    }
  }
  TEST_ASSERT_EQUAL(46, ids.size());
}

void test_saved_style_keys_resolve_legacy_and_survive_a_new_selection() {
  using namespace ui::dice_dialog;
  std::map<std::string, uint8_t> prefs{{"dg2gen", 48}, {"dg2sty", 0}, {"dg2variant", 13}};
  const auto load = [&](const char* key, uint8_t fallback) {
    auto found = prefs.find(key); return found == prefs.end() ? fallback : found->second;
  };
  std::map<std::string, uint16_t> words;
  const auto loadWord = [&](const char* key, uint16_t fallback) {
    auto found = words.find(key); return found == words.end() ? fallback : found->second;
  };
  const auto store = [&](const char* key, uint16_t value) { words[key] = value; };
  auto initial = loadSelection(loadWord, load);
  TEST_ASSERT_EQUAL_STRING("Dub Techno", diceStyleName(initial.genre, initial.style));
  const auto other = diceSelection(Style::Style2StepGarage);
  saveSelection(other.genre, other.style, store);
  prefs["dg2gen"] = 0;
  prefs["dg2sty"] = 0;
  auto saved = loadSelection(loadWord, load);
  TEST_ASSERT_EQUAL(1, words.size());
  TEST_ASSERT_EQUAL_UINT16(0xee19, words.at("dice-style-id"));
  TEST_ASSERT_EQUAL_STRING("2-Step Garage", diceStyleName(saved.genre, saved.style));
  TEST_ASSERT_EQUAL(13, load("dg2variant", 0));
  words.clear();
  auto retired = loadSelection(loadWord, load);
  TEST_ASSERT_EQUAL_STRING("Acid", diceStyleName(retired.genre, retired.style));
}

void test_full_roll_does_not_overwrite_a_protected_track_or_its_shared_patch() {
  project.tracks[12].instr = project.tracks[1].instr;
  project.instruments[project.tracks[12].instr].cutoff = 42;
  project.patterns[9].steps[12][0].note = 61;
  const auto before = project.tracks[12];
  auto opts = select("Dark Psy");
  auto result = diceRoll(project, opts, 0, 17321, scratch);
  TEST_ASSERT_EQUAL(63, result.written);
  TEST_ASSERT_NOT_EQUAL(project.tracks[1].instr, project.tracks[12].instr);
  TEST_ASSERT_EQUAL_MEMORY(&before, &project.tracks[12], sizeof(before));
  TEST_ASSERT_EQUAL(42, project.instruments[project.tracks[12].instr].cutoff);
  TEST_ASSERT_EQUAL(61, project.patterns[9].steps[12][0].note);
}

void test_full_instrument_bank_refuses_before_changing_patch_links_or_music() {
  for (int i = 0; i < kInstruments; ++i)
    std::snprintf(project.instruments[i].name, sizeof(Instrument::name), "OWN%d", i);
  project.patterns[1].steps[5][4].note = 63;
  const auto res = diceRoll(project, select("Dark Psy"), 0, 17321, scratch);
  TEST_ASSERT_EQUAL(0, res.written);
  TEST_ASSERT_NOT_EQUAL(0, res.missingMask);
  for (int i = 0; i < kDiceRoles; ++i) TEST_ASSERT_EQUAL(i, project.tracks[i].instr);
  TEST_ASSERT_EQUAL_STRING("OWN5", project.instruments[5].name);
  TEST_ASSERT_EQUAL(63, project.patterns[1].steps[5][4].note);
}

void test_dub_harmony_and_tail_only_break_at_all_supported_lengths() {
  for (uint8_t steps : {16, 32, 64, 128}) {
    project.reset();
    auto opts = select("Dub Techno");
    opts.variant = 0;  // The D minor ninth to G turnaround belongs to composition A.
    opts.len = steps;
    TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, 17321, scratch).written);
    bool tonic = false, turn = false, dry = false, reply = false, wet = false;
    for (int slot = 0; slot < project.songLen; ++slot) {
      const auto& pat = project.patterns[project.song[slot]];
      for (int at = 0; at < pat.length; ++at) {
        const auto& bass = pat.steps[1][at];
        const auto& top = pat.steps[4][at];
        tonic |= bass.note == 38;
        turn |= bass.note == 31;
        const bool chord = pat.steps[2][at].hasNote();
        if (!std::strcmp(pat.name, "OUTRO")) TEST_ASSERT_FALSE(chord);
        if (!chord) continue;
        const auto* send = top.find(Fx::DLY);
        wet |= send && send->val > 0;
        dry |= top.note == 64 && pat.steps[3][at].note == 60;
        reply |= top.note == 62 && pat.steps[3][at].note == 59;
      }
    }
    TEST_ASSERT_TRUE(tonic && turn && dry && reply && wet);
  }
}

class FixtureLibrary final : public DicePhraseSource {
 public:
  bool pick(int genre, DiceRole role, uint32_t, DicePhrase& out) const override {
    if (genre == 2 && role == DiceRole::Lead) {
      std::strcpy(out.name, "Forest fixture");
      out.root = 5;
      out.bars = 1;
      out.count = 2;
      out.events[0] = {12, 48, 65, 90, 255};
      out.events[1] = {96, 24, 68, 80, 255};
      return true;
    }
    if (genre != 3) return false;
    if (role == DiceRole::Drums) {
      std::strcpy(out.name, "Jump hats fixture");
      out.root = 0;
      out.bars = 1;
      out.count = 3;
      out.events[0] = {0, 12, 36, 120, 0};
      out.events[1] = {24, 12, 42, 65, 2};
      out.events[2] = {72, 12, 38, 93, 1};
      return true;
    }
    out.root = 9;
    out.bars = 4;
    out.scale = uint8_t(ScaleType::Minor);
    out.count = 3;
    if (role == DiceRole::Lead) {
      std::strcpy(out.name, "Fixture lead");
      out.events[0] = {6, 36, 57, 91, 255};
      out.events[1] = {78, 48, 64, 73, 255};
      out.events[2] = {216, 24, 66, 52, 255};
      return true;
    }
    if (role != DiceRole::Chords) return false;
    std::strcpy(out.name, "Fixture chords");
    out.events[0] = {0, 96, 57, 95, 255};
    out.events[1] = {0, 96, 60, 95, 255};
    out.events[2] = {0, 96, 64, 95, 255};
    return true;
  }
};

void test_midi_adapts_a_matched_pair_without_replacing_patches_or_drum_groove() {
  auto opts = select("Liquid DnB");
  opts.root = 2;
  opts.midiPrimary = "Fixture lead";
  opts.midiHarmony = "Fixture chords";
  constexpr uint32_t seed = 17321;
  TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, seed, scratch).written);
  const auto keyPatch = project.instruments[project.tracks[2].instr];
  const auto padPatch = project.instruments[project.tracks[5].instr];
  const auto kick = project.patterns[1].steps[0][0];

  FixtureLibrary library;
  project.reset();
  const auto result = diceRoll(project, opts, 0, seed, scratch, 0, &library);
  TEST_ASSERT_EQUAL((1u << 2) | (1u << 5), result.midiMask);
  const auto& main = project.patterns[1];
  TEST_ASSERT_EQUAL_MEMORY(&keyPatch, &project.instruments[project.tracks[2].instr], sizeof(Instrument));
  TEST_ASSERT_EQUAL_MEMORY(&padPatch, &project.instruments[project.tracks[5].instr], sizeof(Instrument));
  TEST_ASSERT_EQUAL_MEMORY(&kick, &main.steps[0][0], sizeof(Step));
  const auto& lead = main.steps[2];
  TEST_ASSERT_EQUAL(7, lead[3].note - lead[0].note);
  TEST_ASSERT_EQUAL(2, lead[9].note - lead[3].note);
  TEST_ASSERT_EQUAL(91, lead[0].vel);
  TEST_ASSERT_NOT_NULL(lead[0].find(Fx::NDG));
  TEST_ASSERT_EQUAL(25, lead[0].find(Fx::NDG)->val);
  TEST_ASSERT_NOT_NULL(lead[3].find(Fx::GAT));
  TEST_ASSERT_INT_WITHIN(3, 200, gatePercent(lead[3].find(Fx::GAT)->val));
  TEST_ASSERT_NOT_NULL(main.steps[5][0].find(Fx::CHD));
  uint8_t voices[4];
  const int played = chordNotes(main.steps[5][0].note, main.steps[5][0].find(Fx::CHD)->val,
                               project.scaleRoot, static_cast<ScaleType>(project.scaleType), voices);
  TEST_ASSERT_EQUAL(3, played);
  TEST_ASSERT_EQUAL(3, voices[1] - voices[0]);
  TEST_ASSERT_EQUAL(4, voices[2] - voices[1]);
  for (int at = 0; at < main.length; ++at)
    TEST_ASSERT_FALSE(main.steps[3][at].hasNote() || main.steps[4][at].hasNote());
}

void test_midi_fallback_keeps_a_locked_track() {
  auto opts = select("Liquid DnB");
  FixtureLibrary library;
  opts.lockMask = 1u << 2;
  auto& lead = project.patterns[1].steps[2][4];
  lead.note = 77;
  lead.vel = 53;
  const auto result = diceRoll(project, opts, 0, 17321, scratch, 0, &library);
  TEST_ASSERT_EQUAL(0, result.midiMask);
  TEST_ASSERT_EQUAL(77, lead.note);
  TEST_ASSERT_EQUAL(53, lead.vel);
}

void test_dark_psy_imports_a_named_upper_phrase_over_exact_kbbb() {
  auto opts = select("Dark Psy");
  opts.root = 2;
  constexpr uint32_t seed = 17321;
  TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, seed, scratch).written);
  const auto original = relativeCell(project.patterns[1], 1, 0);
  const auto bassKick = project.patterns[1].steps[0][0];
  FixtureLibrary library;
  opts.midiPrimary = "Forest fixture";
  project.reset();
  const auto result = diceRoll(project, opts, 0, seed, scratch, 0, &library);
  TEST_ASSERT_EQUAL(1u << 2, result.midiMask);
  TEST_ASSERT_TRUE(original == relativeCell(project.patterns[1], 1, 0));
  TEST_ASSERT_EQUAL_MEMORY(&bassKick, &project.patterns[1].steps[0][0], sizeof(Step));
  const auto* row = project.patterns[1].steps[2];
  TEST_ASSERT_EQUAL(3, row[4].note - row[1].note);
  TEST_ASSERT_EQUAL(90, row[1].vel);
  TEST_ASSERT_NOT_NULL(row[1].find(Fx::NDG));
}

void test_jump_up_midi_hat_layer_keeps_native_anchors_and_bass() {
  auto opts = select("Jump Up");
  opts.root = 2;
  constexpr uint32_t seed = 17321;
  TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, seed, scratch).written);
  const auto bass = relativeCell(project.patterns[1], 1, 0);
  const auto hook = relativeCell(project.patterns[1], 2, 0);
  uint16_t anchors[32];
  for (int at = 0; at < 32; ++at) anchors[at] = laneMask(project.patterns[1].steps[0][at]) & 3;
  FixtureLibrary library;
  opts.midiPrimary = "Jump hats fixture";
  project.reset();
  const auto result = diceRoll(project, opts, 0, seed, scratch, 0, &library);
  TEST_ASSERT_EQUAL(1u, result.midiMask);
  TEST_ASSERT_TRUE(bass == relativeCell(project.patterns[1], 1, 0));
  TEST_ASSERT_TRUE(hook == relativeCell(project.patterns[1], 2, 0));
  const auto* drums = project.patterns[1].steps[0];
  for (int at = 0; at < 32; ++at) TEST_ASSERT_EQUAL_UINT16(anchors[at], laneMask(drums[at]) & 3);
  TEST_ASSERT_TRUE(laneOn(drums[1], 2));
  TEST_ASSERT_EQUAL(65, drums[1].note);
  TEST_ASSERT_FALSE(laneOn(drums[2], 2));
}

void test_rolling_different_seeds_varies_bass_drums_harmony_and_timbres() {
  for (const char* name : {"Acid House", "Classic Trance", "Liquid DnB", "Detroit Techno", "Jungle"}) {
    auto opts = select(name);
    opts.root = 2;  // fix tonic to verify genuine compositional and timbral diversity
    std::set<std::string> basses, leads, drums, timbres;
    for (uint32_t seed = 10; seed < 26; ++seed) {
      project.reset();
      TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, seed, scratch).written);
      const auto& main = project.patterns[1];
      basses.insert(relativeCell(main, 1, 0) + relativeCell(main, 1, 32));
      leads.insert(relativeCell(main, 2, 0) + relativeCell(main, 2, 32));
      std::string d;
      for (int at = 0; at < 64; ++at) d += char(laneMask(main.steps[0][at]) & 0x3f);
      drums.insert(d);
      const auto& leadPatch = project.instruments[project.tracks[2].instr];
      const auto& bassPatch = project.instruments[project.tracks[1].instr];
      std::string tm;
      tm += char(leadPatch.type);
      tm += char(leadPatch.synOsc[0]);
      tm += char(leadPatch.fltMode);
      tm += char(leadPatch.cutoff);
      tm += char(bassPatch.synOsc[0]);
      tm += char(bassPatch.fltMode);
      tm += char(bassPatch.cutoff);
      timbres.insert(tm);
    }
    TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(6, basses.size(), name);
    TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(6, leads.size(), name);
    TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(6, drums.size(), name);
    TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(6, timbres.size(), name);
  }
}

void test_four_chord_progressions_play_all_four_bars_in_64_step_patterns() {
  for (const char* name : {"Classic Trance", "Uplifting", "Liquid DnB", "Detroit Techno", "Darkwave"}) {
    auto opts = select(name);
    opts.root = 2;
    project.reset();
    TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, 17321, scratch).written);
    const auto& main = project.patterns[1];
    std::set<int> bassRootsPerBar;
    for (int bar = 0; bar < 4; ++bar) {
      for (int beat = 0; beat < 16; ++beat) {
        if (main.steps[1][bar * 16 + beat].hasNote()) {
          bassRootsPerBar.insert(main.steps[1][bar * 16 + beat].note % 12);
          break;
        }
      }
    }
    TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(3, bassRootsPerBar.size(), name);
  }
}

void test_song_arrangement_starts_with_intro_and_ends_with_outro() {
  for (auto form : {DiceForm::Develop, DiceForm::Arrange}) {
    auto opts = select("Classic Trance");
    opts.form = form;
    const int outroPat = (form == DiceForm::Arrange) ? 5 : 3;
    for (uint8_t take : {0, 4, 8, 12}) {
      project.reset();
      opts.variant = take;
      TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, 17321, scratch).written);
      TEST_ASSERT_EQUAL(0, project.song[0]);
      TEST_ASSERT_EQUAL(outroPat, project.song[project.songLen - 1]);
      // Never return to INTRO after the opening intro bars!
      bool leftIntro = false;
      for (int slot = 0; slot < project.songLen; ++slot) {
        if (project.song[slot] != 0) leftIntro = true;
        else TEST_ASSERT_FALSE(leftIntro);
      }
    }
  }
}

void test_build_section_has_riser_and_filter_sweep_and_six_lane_kit() {
  auto opts = select("Uplifting");
  opts.form = DiceForm::Arrange;
  TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, 17321, scratch).written);
  const auto* kit = project.kitOf(0);
  TEST_ASSERT_NOT_NULL(kit);
  int usedLanes = 0;
  for (int l = 0; l < 6; ++l) usedLanes += (kit->kit[l].instr < kInstruments);
  TEST_ASSERT_EQUAL(6, usedLanes);
  const auto& build = project.patterns[3];  // BUILD
  int fltLocks = 0;
  int kickHits = 0;
  for (int at = 0; at < build.length; ++at) {
    if (build.steps[0][at].hasNote() && laneOn(build.steps[0][at], 0)) ++kickHits;
    if (build.steps[2][at].find(Fx::FLT)) ++fltLocks;
  }
  TEST_ASSERT_EQUAL(0, kickHits);
  TEST_ASSERT_GREATER_THAN(0, fltLocks);
}

void test_density_sparse_normal_busy_clearly_changes_note_and_drum_activity() {
  auto countActivity = [&](const char* styleName, DiceDensity density) {
    project.reset();
    auto opts = select(styleName);
    opts.density = density;
    TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, 17321, scratch).written);
    const auto& pat = project.patterns[1];  // MAIN
    int hits = 0;
    for (int t = 0; t < 6; ++t) {
      for (int at = 0; at < pat.length; ++at) {
        const auto& s = pat.steps[t][at];
        if (!s.hasNote()) continue;
        if (t == 0) {
          for (int lane = 0; lane < 6; ++lane) hits += laneOn(s, lane);
        } else {
          ++hits;
        }
      }
    }
    return hits;
  };
  for (const char* name : {"Acid House", "Warehouse Techno", "Liquid DnB", "Classic Trance",
                           "Dub Techno", "UK Garage", "Dark Psy", "Space Ambient"}) {
    const int sparse = countActivity(name, DiceDensity::Sparse);
    const int normal = countActivity(name, DiceDensity::Normal);
    const int busy = countActivity(name, DiceDensity::Busy);
    TEST_ASSERT_GREATER_THAN_MESSAGE(sparse, normal, name);
    TEST_ASSERT_GREATER_THAN_MESSAGE(normal, busy, name);
  }
}

void test_build_section_varies_across_seeds() {
  for (const char* name : {"Warehouse Techno", "Uplifting", "Liquid DnB"}) {
    std::set<std::vector<uint16_t>> buildPatterns;
    for (uint32_t seed : {11u, 77u, 333u, 909u, 2025u, 4444u, 7777u, 17321u}) {
      project.reset();
      auto opts = select(name);
      opts.form = DiceForm::Arrange;
      TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, seed, scratch).written);
      const auto& build = project.patterns[3];
      std::vector<uint16_t> sig;
      for (int at = 0; at < build.length; ++at) {
        const auto& s = build.steps[0][at];
        if (s.hasNote()) TEST_ASSERT_FALSE(laneOn(s, 0));  // never kick in BUILD
        sig.push_back(s.hasNote() ? laneMask(s) : 0);
      }
      buildPatterns.insert(std::move(sig));
    }
    TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(3, int(buildPatterns.size()), name);
  }
}

void test_acid_bass_varies_rhythm_accents_and_filter_across_seeds() {
  for (const char* name : {"Acid", "Acid House", "Acid Techno", "Acid Breaks"}) {
    std::set<std::string> signatures;
    for (uint32_t seed : {17u, 101u, 333u, 777u, 1234u, 4567u, 9999u, 17321u}) {
      project.reset();
      auto opts = select(name);
      opts.root = 0;
      TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, seed, scratch).written);
      const auto& bassInst = project.instruments[project.tracks[1].instr];
      TEST_ASSERT_TRUE_MESSAGE(bassInst.synAcid, name);
      const auto& main = project.patterns[1];
      std::string sig;
      for (int at = 0; at < 32; ++at) {
        const auto& s = main.steps[1][at];
        if (!s.hasNote()) { sig += '.'; continue; }
        sig += char('0' + (s.note % 12));
        sig += (s.vel >= 105) ? '!' : '_';
        if (s.find(Fx::SLD)) sig += '~';
      }
      signatures.insert(std::move(sig));
    }
    TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(5, int(signatures.size()), name);
  }
}

void test_lead_melody_repeats_bar0_motif_in_bar2_and_stays_smooth() {
  for (const char* name : {"Classic Trance", "Uplifting", "Darkwave", "Detroit Techno", "Happy Hardcore"}) {
    project.reset();
    auto opts = select(name);
    opts.len = 64;
    TEST_ASSERT_EQUAL(63, diceRoll(project, opts, 0, 17321, scratch).written);
    const auto& main = project.patterns[1];
    // Bar 0 and Bar 2 must share the exact same rhythmic onset pattern for instant hook recognition!
    uint16_t mask0 = 0, mask2 = 0;
    int prev = -1;
    int wildLeaps = 0;
    for (int at = 0; at < 64; ++at) {
      const auto& s = main.steps[2][at];
      if (!s.hasNote()) continue;
      if (at < 16) mask0 |= static_cast<uint16_t>(1u << at);
      if (at >= 32 && at < 48) mask2 |= static_cast<uint16_t>(1u << (at - 32));
      if (prev >= 0 && std::abs(int(s.note) - prev) > 14) ++wildLeaps;
      prev = s.note;
    }
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(mask0, mask2, name);
    TEST_ASSERT_EQUAL_MESSAGE(0, wildLeaps, name);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_menu_exposes_the_exact_ten_groups_and_forty_six_styles);
  RUN_TEST(test_dark_psy_keeps_kbbb_in_the_default_main);
  RUN_TEST(test_dub_chord_sends_echo_and_jump_up_keeps_the_backbeat);
  RUN_TEST(test_liquid_dnb_has_warm_keys_and_a_held_modulated_chord);
  RUN_TEST(test_extra_percussion_is_selected_by_style);
  RUN_TEST(test_seeds_choose_different_motifs_at_the_same_tonic);
  RUN_TEST(test_four_takes_have_a_different_opening_hook_and_song_arc);
  RUN_TEST(test_new_seed_skips_the_previous_composition_family);
  RUN_TEST(test_drum_phrases_vary_while_style_anchors_hold);
  RUN_TEST(test_every_composition_has_a_foreground_at_all_pattern_lengths);
  RUN_TEST(test_answer_voice_uses_a_gap_in_the_foreground);
  RUN_TEST(test_phrase_repeats_in_main_and_reuses_beginning_in_answer);
  RUN_TEST(test_partial_foreground_roll_uses_the_same_phrase_in_main);
  RUN_TEST(test_every_menu_style_rolls_through_normal_all_and_orders_native_patterns);
  RUN_TEST(test_saved_style_keys_resolve_legacy_and_survive_a_new_selection);
  RUN_TEST(test_full_roll_does_not_overwrite_a_protected_track_or_its_shared_patch);
  RUN_TEST(test_full_instrument_bank_refuses_before_changing_patch_links_or_music);
  RUN_TEST(test_dub_harmony_and_tail_only_break_at_all_supported_lengths);
  RUN_TEST(test_midi_adapts_a_matched_pair_without_replacing_patches_or_drum_groove);
  RUN_TEST(test_midi_fallback_keeps_a_locked_track);
  RUN_TEST(test_dark_psy_imports_a_named_upper_phrase_over_exact_kbbb);
  RUN_TEST(test_jump_up_midi_hat_layer_keeps_native_anchors_and_bass);
  RUN_TEST(test_rolling_different_seeds_varies_bass_drums_harmony_and_timbres);
  RUN_TEST(test_four_chord_progressions_play_all_four_bars_in_64_step_patterns);
  RUN_TEST(test_song_arrangement_starts_with_intro_and_ends_with_outro);
  RUN_TEST(test_build_section_has_riser_and_filter_sweep_and_six_lane_kit);
  RUN_TEST(test_density_sparse_normal_busy_clearly_changes_note_and_drum_activity);
  RUN_TEST(test_build_section_varies_across_seeds);
  RUN_TEST(test_acid_bass_varies_rhythm_accents_and_filter_across_seeds);
  RUN_TEST(test_lead_melody_repeats_bar0_motif_in_bar2_and_stays_smooth);
  return UNITY_END();
}
