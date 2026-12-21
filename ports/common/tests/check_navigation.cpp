#include "audio/audio.h"
#include "brick_runtime.h"
#include "engine/engine.h"
#include "fx_info.h"
#include "hw/sdcard.h"
#include "link/bank_client.h"
#include "sample_set.h"
#include "scene.h"
#include "storage/presets.h"
#include "storage/remote_fs.h"
#include "synth_syn_calibration.h"
#include "ui/app.h"
#include "ui/bank_screen.h"
#include "ui/grid_screen.h"
#include "ui/inst_screen.h"
#include "ui/keyboard.h"
#include "ui/param_list.h"
#include "ui/preset_browser.h"
#include "ui/sample_editor.h"
#include "ui/track_screen.h"
#include "ui/wt_draw.h"
#include "deck_panel.h"
#include "ui_brick_controls.h"
#include "ui_controls.h"
#include "wav.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
using Axis = hw::InputAxis;
using Type = hw::InputType;
constexpr hw::InputEvent up{Type::EncTurn, -1, false, Axis::Vertical};
constexpr hw::InputEvent down{Type::EncTurn, 1, false, Axis::Vertical};
constexpr hw::InputEvent left{Type::EncTurn, -1, false, Axis::Horizontal};
constexpr hw::InputEvent right{Type::EncTurn, 1, false, Axis::Horizontal};
constexpr hw::InputEvent click{Type::EncClick, 0, false};

void require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

void keyboard() {
  ui::Keyboard kb;
  std::string text;
  auto accept = [&](const char* value) { text = value; };
  kb.open("NAME", "", accept);
  // Start on OK. Type '_KL', delete L, cross OK and DEL, and return to the same L.
  for (auto event : {up, click, up, click, right, click, down, click, down, up, up, click, down, down, click})
    kb.onInput(event);
  require(!kb.isOpen() && text == "_KL", "name keyboard lost its column at DEL/OK");

  kb.open("PASSWORD", "", accept, true);
  // OK -> symbols switch -> SPACE -> comma in the same column -> switch -> OK.
  for (auto event : {left, click, up, click, up, click, down, down, right, click}) kb.onInput(event);
  require(!kb.isOpen() && text == " ,", "symbol keyboard wide keys");

  kb.open("NAME", "", accept);
  kb.onInput({Type::EncTurn, 1, false});  // Firmware encoder wraps from OK to 1.
  for (auto event : {left, click}) kb.onInput(event);
  kb.onInput({Type::EncTurn, -1, false});
  kb.onInput(click);
  require(!kb.isOpen() && text == "1", "keyboard edges or encoder wrap");
}

void qwerty() {
  ui::Keyboard kb;
  std::string text;
  kb.open("PASS", "", [&](const char* value) { text = value; }, true);
  kb.onInput({Type::EncTurn, 1, false});  // First digit.
  const std::string rows[] = {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm_"};
  std::string expected;
  for (int row = 0; row < 4; ++row) {
    const auto& keys = rows[row];
    expected += keys;
    kb.onInput(click);
    for (size_t i = 1; i < keys.size(); ++i) {
      kb.onInput(right);
      kb.onInput(click);
    }
    if (row < 3) {
      for (size_t i = 1; i < keys.size(); ++i) kb.onInput(left);
      kb.onInput(down);
    }
  }
  kb.onInput(left);  // Shift + M on the password keyboard.
  kb.onInput({Type::EncClick, 0, true});
  kb.onInput(down);
  kb.onInput(click);
  require(text == expected + "M", "QWERTY rows, case or punctuation");
}

void textField() {
  ui::Keyboard kb;
  std::string text;
  auto accept = [&](const char* value) { text = value; };
  auto field = [&] {
    for (int i = 0; i < 5; ++i) kb.onInput(up);  // OK -> top key 8 -> text field
  };
  auto fromTopToOk = [&] {
    for (int i = 0; i < 4; ++i) kb.onInput(down);
    kb.onInput(click);
  };
  kb.open("NAME", "ABCD", accept);
  field();
  // Change C to D; return to the top key and insert 8 immediately before that D.
  for (auto ev : {left, left, up, click, click}) kb.onInput(ev);
  fromTopToOk();
  require(!kb.isOpen() && text == "AB8DD", "field cursor, single-character cycling, middle insertion");

  kb.open("NAME", "ABCD", accept);
  field();
  for (auto ev : {left, left, click, right, down, down, down, click, down, click}) kb.onInput(ev);
  require(!kb.isOpen() && text == "ACD", "DEL removes the character before the middle cursor");

  kb.open("NAME", "1234567890123456", accept);
  field();
  for (auto ev : {right, up, left, up, click, click}) kb.onInput(ev);
  fromTopToOk();
  require(text == "1234567890123457", "full name remains editable within its length limit");

  std::string password(63, 'x');
  kb.open("PASS", password.c_str(), accept, true);
  field();
  for (int i = 0; i < 70; ++i) kb.onInput(left);
  for (auto ev : {up, click, click}) kb.onInput(ev);
  fromTopToOk();
  require(text == "y" + password.substr(1), "long password cursor at first character");

  kb.open("PASS", "", accept, true);
  field();
  for (auto ev : {up, right, up, left, down, click}) kb.onInput(ev);
  fromTopToOk();
  require(text == "`a", "empty text and printable symbols");
}

void bank() {
  setenv("DTRK_MIDI_OUT", "/dev/null", 1);
  auto project = std::make_unique<mt::Project>();
  project->reset();
  engine::begin(project.get());
  auto app = std::make_unique<ui::App>();
  ui::BankScreen bank(*app);
  bank.onEnter();
  auto chosen = [&] {
    bank.onInput({Type::EncClick, 0, true});
    return engine::status().pattern;
  };
  for (auto event : {up, left, right, down}) bank.onInput(event);
  require(chosen() == 5, "BANK move from P01 to P06");
  for (auto event : {right, right, right, down, down, down, down}) bank.onInput(event);
  require(chosen() == 15, "BANK right and bottom boundaries");
  for (auto event : {up, left, left, left, left}) bank.onInput(event);
  require(chosen() == 8, "BANK left boundary jumped rows");
  bank.onInput({Type::EncTurn, -9, false});
  require(chosen() == 15, "BANK firmware encoder wrap");
}

void pianoRoll() {
  setenv("DTRK_MIDI_OUT", "/dev/null", 1);
  auto project = std::make_unique<mt::Project>();
  project->reset();
  project->tracks[0].instr = 0;
  project->instruments[0].type = mt::InstrType::Synth;
  project->tracks[1].instr = 1;
  project->instruments[1].type = mt::InstrType::Kit;
  LGFX lcd;
  require(lcd.begin(false, true), "headless lcd for pianoRoll");
  engine::begin(project.get());
  auto app = std::make_unique<ui::App>();
  app->begin(&lcd, project.get());

  // Switch GRID to Piano Roll (Overview -> Detail -> Roll via 2x R2).
  app->cycleBrickPage(1);
  app->cycleBrickPage(1);
  auto& grid = app->grid();
  auto& steps0 = project->patterns[0].steps[0];

  // Melodic track: place initial note at step 0, then test spatial Left/Right/Up/Down and Select+Up octave.
  grid.onATap(false);
  const uint8_t startNote = steps0[0].note;
  require(startNote > 0 && startNote < 120, "piano roll initial note");

  // Horizontal D-pad moves steps (note: Controls::arrow sets shift=true on horizontal).
  const hw::InputEvent dpadRight{Type::EncTurn, 1, true, Axis::Horizontal, false};
  const hw::InputEvent dpadLeft{Type::EncTurn, -1, true, Axis::Horizontal, false};
  const hw::InputEvent dpadUp{Type::EncTurn, -1, false, Axis::Vertical, false};
  const hw::InputEvent dpadDown{Type::EncTurn, 1, false, Axis::Vertical, false};
  const hw::InputEvent shiftUp{Type::EncTurn, -1, true, Axis::Vertical, true};

  grid.onInput(dpadRight);
  grid.onInput(dpadUp);  // Up raises pitch (+1 semitone) at step 1.
  grid.onATap(false);
  require(steps0[1].note == startNote + 1, "piano roll Right=step+1, Up=pitch+1");

  grid.onInput(dpadLeft);
  grid.onInput(dpadDown);
  grid.onInput(dpadDown);  // Back to step 0, pitch -1 from startNote.
  grid.onATap(false);
  require(steps0[0].note == startNote - 1, "piano roll Left=step-1, Down=pitch-1");

  grid.onInput(shiftUp);  // Select+Up raises pitch by 1 octave (+12).
  grid.onInput(dpadRight);
  grid.onInput(dpadRight);  // Step 2.
  grid.onATap(false);
  require(steps0[2].note == startNote - 1 + 12, "piano roll Select+Up octave jump");

  // Hardware encoder (Axis::Encoder) keeps original turn=step, shift+turn=pitch behavior.
  grid.onInput({Type::EncTurn, 1, false, Axis::Encoder});  // Step 3.
  grid.onInput({Type::EncTurn, 1, true, Axis::Encoder});   // Pitch +1.
  grid.onATap(false);
  require(steps0[3].note == startNote - 1 + 13, "piano roll encoder preserves original mapping");

  // KIT track: curStep_ is 3 from above; Right moves to step 4, Down moves to lane 1.
  app->moveBrickTrack(1);
  auto& steps1 = project->patterns[0].steps[1];
  grid.onInput(dpadRight);  // Step 4.
  grid.onInput(dpadDown);   // Lane 1.
  grid.onATap(false);
  require(mt::laneOn(steps1[4], 1) && !mt::laneOn(steps1[4], 0), "KIT roll Right=step+1, Down=lane+1");
  grid.onInput(dpadUp);     // Lane 0.
  grid.onATap(false);
  require(mt::laneOn(steps1[4], 0), "KIT roll Up=lane-1");

  // Automation view (L2 from Overview wraps to Automation; from Roll, R2 goes to Automation):
  // Left/Right move step horizontally, Up/Down cycle automation parameter.
  app->moveBrickTrack(-1);  // Back to track 0.
  app->cycleBrickPage(1);   // Roll -> Automation.
  require(grid.wantsHDrag(), "in Automation view");
  // Currently at step 4, param 0 (automationFx(0)).
  grid.onInput(dpadRight);  // Step 5.
  grid.onATap(false);       // Writes default of param 0 at step 5.
  require(mt::automationGet(steps0[5], mt::automationFx(0)) >= 0, "Automation Right=step+1");
  grid.onInput(dpadDown);   // Switch to param 1.
  grid.onInput(dpadLeft);   // Back to step 4.
  grid.onATap(false);       // Writes default of param 1 at step 4.
  require(mt::automationGet(steps0[4], mt::automationFx(1)) >= 0, "Automation Down=param+1, Left=step-1");
}

void wtDrawNav() {
  auto project = std::make_unique<mt::Project>();
  project->reset();
  LGFX lcd;
  require(lcd.begin(false, true), "headless lcd for wtDrawNav");
  engine::begin(project.get());
  auto app = std::make_unique<ui::App>();
  app->begin(&lcd, project.get());

  ui::WtDraw wt(*app);
  require(wt.open(nullptr, {}, true), "WtDraw open in Morph mode");
  const hw::InputEvent dpadRight{Type::EncTurn, 1, true, Axis::Horizontal, false};
  const hw::InputEvent dpadUp{Type::EncTurn, -1, false, Axis::Vertical, false};
  // Enable draw cursor (Select+click), move horizontally with Right, paint upward with Up.
  wt.onInput({Type::EncClick, 0, true});
  wt.onInput(dpadRight);
  wt.onInput(dpadUp);
  wt.close();
}

void presetBrowser(const std::string& dir) {
  require(hw::sdBegin(), "sdBegin for presetBrowser");

  auto project = std::make_unique<mt::Project>();
  project->reset();
  project->tracks[0].instr = 0;
  project->instruments[0].type = mt::InstrType::Synth;
  snprintf(project->instruments[0].name, sizeof(project->instruments[0].name), "MYLEAD");
  LGFX lcd;
  require(lcd.begin(false, true), "headless lcd for presetBrowser");
  engine::begin(project.get());
  auto app = std::make_unique<ui::App>();
  app->begin(&lcd, project.get());

  const hw::InputEvent dpadRight{Type::EncTurn, 1, true, Axis::Horizontal, false};
  const hw::InputEvent dpadLeft{Type::EncTurn, -1, true, Axis::Horizontal, false};
  const hw::InputEvent dpadUp{Type::EncTurn, -1, false, Axis::Vertical, false};
  const hw::InputEvent dpadDown{Type::EncTurn, 1, false, Axis::Vertical, false};
  const hw::InputEvent backBtn{Type::EncLong, 0, false};

  ui::PresetBrowser browser(*app);
  // Save mode in empty folder (cursor starts at row 0): Up enters header button 0 (SAVE),
  // Right moves to +DIR (1), A opens FOLDER NAME keyboard.
  browser.open(ui::PresetBrowser::Mode::Save, 0);
  require(browser.isOpen(), "save browser opened");
  browser.onInput(dpadUp);     // focus SAVE (0)
  browser.onInput(dpadRight);  // focus +DIR (1)
  browser.onInput(click);      // open folder name keyboard
  // Keyboard starts on OK; move up to key and type one char then OK.
  browser.onInput(dpadUp);
  browser.onInput(click);
  browser.onInput(dpadDown);
  browser.onInput(click);      // confirm folder creation
  require(browser.isOpen(), "save browser stays open after +DIR");

  // From non-empty list (folder exists), Right enters header button 0 (SAVE); Down returns to list;
  // Right -> A opens PRESET NAME keyboard (pre-filled MYLEAD) -> click OK saves preset and closes.
  browser.onInput(dpadRight);
  browser.onInput(dpadDown);   // back to list
  browser.onInput(dpadRight);  // focus SAVE (0)
  browser.onInput(click);      // open PRESET NAME keyboard (initial "MYLEAD", cursor on OK)
  browser.onInput(click);      // confirm OK -> saves MYLEAD.mti and closes
  require(!browser.isOpen(), "save via header SAVE closed browser");
  require(storage::presetExists("/presets/SYNTH", "MYLEAD"), "saved MYLEAD.mti via header SAVE");

  // Save mode CANCEL via Left -> focus button 2 (CANCEL) -> A closes.
  browser.open(ui::PresetBrowser::Mode::Save, 0);
  browser.onInput(dpadLeft);   // focus CANCEL (2)
  browser.onInput(backBtn);    // B returns focus to list without closing
  require(browser.isOpen(), "B exits header focus back to list");
  browser.onInput(dpadLeft);   // focus CANCEL (2)
  browser.onInput(click);      // confirm CANCEL
  require(!browser.isOpen(), "CANCEL header button closed browser");

  // Load mode: navigate into SYNTH user folder, select MYLEAD, Right (APPLY) -> Right (DELETE) -> A opens delete menu.
  browser.open(ui::PresetBrowser::Mode::Load, 0);
  // Row 1 is [FACTORY], row 2 is FM, row 3 is SYNTH.
  browser.onInput(dpadDown);   // FM
  browser.onInput(dpadDown);   // SYNTH
  browser.onInput(click);      // enter /presets/SYNTH
  // Row 1 is the created folder, row 2 is MYLEAD.
  browser.onInput(dpadDown);   // select MYLEAD
  browser.onInput(dpadRight);  // focus APPLY (0)
  browser.onInput(dpadRight);  // focus DELETE (1)
  browser.onInput(click);      // open DELETE MYLEAD? menu
  require(app->menu().isOpen(), "DELETE header button opened confirmation menu");
  // Menu: row 0 Cancel, row 1 Delete.
  app->onInput(dpadDown);
  app->onInput(click);
  require(!storage::presetExists("/presets/SYNTH", "MYLEAD"), "DELETE removed MYLEAD.mti");
  browser.close(false);
  (void)dir;
}

void sampleEditorNav() {
  require(hw::sdBegin(), "sdBegin for sampleEditorNav");

  auto project = std::make_unique<mt::Project>();
  project->reset();
  LGFX lcd;
  require(lcd.begin(false, true), "headless lcd for sampleEditorNav");
  storage::remoteFs();
  audio::begin(project.get());
  engine::begin(project.get());

  // Import a tiny valid WAV into the sample bank so SampleEditor has frames > 0.
  std::vector<int16_t> pcm(4096, 12000);
  const char* samplePath = "/samples/nav_test.wav";
  auto& d = brick::disk();
  auto* f = d.openWrite(samplePath);
  require(f != nullptr, "openWrite sample for sampleEditorNav");
  uint8_t head[mt::kWavHeaderBytes];
  mt::wavHeader(head, 4096, 44100, 60, mt::sampleCrc(pcm.data(), 4096));
  require(f->write(head, sizeof(head)) && f->write(pcm.data(), pcm.size() * 2) && d.closeWrite(),
          "write sample wav");
  mt::ImportOut imp;
  require(audio::importToCache(samplePath, imp) == audio::BankResult::Ok && imp.frames == 4096,
          "import sample into bank");
  require(mt::projSampleSet(*project, "nav_test", imp.crc, imp.frames) == 0, "bind project sample");

  mt::Instrument& inst = project->instruments[0];
  inst.type = mt::InstrType::Sample;
  snprintf(inst.sample, sizeof(inst.sample), "nav_test");
  inst.start = 0;
  inst.end = 0xFFFF;

  auto app = std::make_unique<ui::App>();
  app->begin(&lcd, project.get());

  std::string lastHint;
  ui::setParamHintObserver([&](const char* text) { lastHint = text ? text : ""; });

  ui::SampleEditor ed(*app);
  ed.bind(0);
  ed.enter(false);
  require(ed.onMarkerRow() && !ed.editing(), "SampleEditor starts on Marker row, not editing");

  const hw::InputEvent dpadRight{Type::EncTurn, 1, true, Axis::Horizontal, false};
  const hw::InputEvent dpadLeft{Type::EncTurn, -1, true, Axis::Horizontal, false};
  const hw::InputEvent holdRight{Type::EditTurn, 1, true, Axis::Horizontal, false};
  const hw::InputEvent holdLeft{Type::EditTurn, -1, true, Axis::Horizontal, false};
  const hw::InputEvent editEnd{Type::EditEnd, 0, false};
  const hw::InputEvent editCancel{Type::EditCancel, 0, false};

  // Click on Marker enters edit mode without a READ ONLY hint, and Right/Left move Start marker.
  ed.onInput(click);
  require(ed.editing(), "EncClick on Marker enters edit mode");
  require(lastHint.empty(), "EncClick on Marker does not show READ ONLY");
  const uint16_t start0 = inst.start;
  ed.onInput(dpadRight);
  require(inst.start > start0, "Right while editing moves Start marker right");
  const uint16_t start1 = inst.start;
  ed.onInput(dpadLeft);
  require(inst.start < start1, "Left while editing moves Start marker left");
  ed.onInput(click);
  require(!ed.editing(), "second EncClick exits Marker edit mode");

  // While not editing, Right/Left on Marker select next/prev marker (S -> E -> S).
  ed.onInput(dpadRight);  // S -> E
  require(!ed.editing(), "Right on Marker (not editing) switches marker without editing");
  const uint16_t end0 = inst.end;
  ed.onInput(holdLeft);   // A + Left moves E marker left without READ ONLY
  require(ed.editing(), "A + Left enters hold-edit on Marker");
  require(lastHint.empty(), "A + Left on Marker does not show READ ONLY");
  require(inst.end < end0, "A + Left moves End marker left");
  ed.onInput(editEnd);
  require(!ed.editing(), "EditEnd exits hold-edit keeping new End position");
  const uint16_t end1 = inst.end;
  require(end1 < end0, "End marker kept after EditEnd");

  // EditCancel restores marker position.
  ed.onInput(holdLeft);
  require(inst.end < end1, "second A + Left moves End marker further left");
  ed.onInput(editCancel);
  require(!ed.editing() && inst.end == end1, "EditCancel restores End marker");

  // Verify InstScreen routes Left/Right on Marker to stepMarker while Select + Right still
  // switches instrument. Pages: MAIN (0) -> ENV (1) -> SMPL (2).
  app->setTab(ui::Tab::Inst);
  app->cycleBrickPage(2);  // MAIN -> SMPL (SampleEditor)
  const hw::InputEvent selectRight{Type::EncTurn, 1, true, Axis::Horizontal, true};
  app->onInput(dpadRight);   // should step marker S -> E on I01, NOT switch to I02
  app->onInput(holdLeft);    // moves E of I01
  app->onInput(editEnd);
  require(inst.end < end1, "InstScreen forwards Left/Right on Marker to stepMarker");
  const uint16_t endI01 = inst.end;
  app->onInput(selectRight);  // Select + Right switches to I02
  app->onInput(holdLeft);     // acts on I02, leaving I01 untouched
  app->onInput(editEnd);
  require(project->instruments[0].end == endI01, "Select + Right switches instrument");
}

void envAttackStep() {
  // Unit check: every +/-1 step skips flat millisecond plateaus symmetrically on both maps.
  uint8_t v = 0;
  for (int i = 0; i < 12; ++i) {
    const uint16_t prev = mt::synAttackMs(v);
    v = mt::stepTimeParam(v, 1, mt::synAttackMs);
    require(mt::synAttackMs(v) > prev, "synAttackMs +1 always increases ms");
  }
  while (v > 0) {
    const uint16_t prev = mt::synAttackMs(v);
    v = mt::stepTimeParam(v, -1, mt::synAttackMs);
    require(mt::synAttackMs(v) < prev, "synAttackMs -1 always decreases ms");
  }
  // Upper edge of the 13-value 1 ms plateau (raw 17) returns to 0 ms (raw 0) in a single step.
  require(mt::synAttackMs(17) == 1 && mt::stepTimeParam(17, -1, mt::synAttackMs) == 0,
          "synAttackMs 1 ms -> 0 ms in one press");
  // Coarse +10 from raw 5 (1 ms) must not stall at raw 15 (still 1 ms).
  require(mt::synAttackMs(mt::stepTimeParam(5, 10, mt::synAttackMs)) > 1,
          "synAttackMs +10 advances past 1 ms plateau");

  // Same for envTimeMs (0..10 ms plateaus).
  v = 0;
  for (int expected = 1; expected <= 10; ++expected) {
    v = mt::stepTimeParam(v, 1, mt::envTimeMs);
    require(mt::envTimeMs(v) == expected, "envTimeMs +1 steps 1..10 ms one ms per press");
  }
  for (int expected = 9; expected >= 0; --expected) {
    v = mt::stepTimeParam(v, -1, mt::envTimeMs);
    require(mt::envTimeMs(v) == expected, "envTimeMs -1 steps 9..0 ms one ms per press");
  }
  require(v == 0, "envTimeMs settles at raw 0");

  // End-to-end through InstScreen -> ENV -> Attack on SYNTH and CHIP.
  auto project = std::make_unique<mt::Project>();
  project->reset();
  project->instruments[0].type = mt::InstrType::Synth;
  project->instruments[0].attack = 0;
  LGFX lcd;
  require(lcd.begin(false, true), "headless lcd for envAttackStep");
  engine::begin(project.get());
  auto app = std::make_unique<ui::App>();
  app->begin(&lcd, project.get());
  app->setTab(ui::Tab::Inst);
  app->cycleBrickPage(1);  // MAIN -> ENV (row 0 = Attack)

  const hw::InputEvent holdRight{Type::EditTurn, 1, true, Axis::Horizontal, false};
  const hw::InputEvent holdLeft{Type::EditTurn, -1, true, Axis::Horizontal, false};
  const hw::InputEvent editEnd{Type::EditEnd, 0, false};

  app->onInput(holdRight);
  app->onInput(editEnd);
  require(mt::synAttackMs(project->instruments[0].attack) == 1, "INST ENV Attack A+Right 0 ms -> 1 ms");
  app->onInput(holdRight);
  app->onInput(editEnd);
  require(mt::synAttackMs(project->instruments[0].attack) == 2, "INST ENV Attack A+Right 1 ms -> 2 ms");
  app->onInput(holdLeft);
  app->onInput(editEnd);
  require(mt::synAttackMs(project->instruments[0].attack) == 1, "INST ENV Attack A+Left 2 ms -> 1 ms");
  app->onInput(holdLeft);
  app->onInput(editEnd);
  require(project->instruments[0].attack == 0 && mt::synAttackMs(project->instruments[0].attack) == 0,
          "INST ENV Attack A+Left 1 ms -> 0 ms in one press");
}

void messiaenScales() {
  static constexpr struct {
    mt::ScaleType type;
    uint16_t mask;
    int degrees;
    const char* name;
  } kModes[] = {
      {mt::ScaleType::Messiaen1, 0x0555, 6, "Messiaen 1"},
      {mt::ScaleType::Messiaen2, 0x06DB, 8, "Messiaen 2"},
      {mt::ScaleType::Messiaen3, 0x0DDD, 9, "Messiaen 3"},
      {mt::ScaleType::Messiaen4, 0x09E7, 8, "Messiaen 4"},
      {mt::ScaleType::Messiaen5, 0x08E3, 6, "Messiaen 5"},
      {mt::ScaleType::Messiaen6, 0x0D75, 8, "Messiaen 6"},
      {mt::ScaleType::Messiaen7, 0x0BEF, 10, "Messiaen 7"},
  };
  for (const auto& m : kModes) {
    require(mt::scaleMask(m.type) == m.mask, "Messiaen scale mask matches definition");
    require(mt::scaleDegrees(m.type) == m.degrees, "Messiaen degree count matches definition");
    require(std::string(mt::scaleName(m.type)) == m.name, "Messiaen scale name matches");
    require(mt::moveDegrees(60, m.degrees, 0, m.type) == 72, "Messiaen octave step up");
    require(mt::moveDegrees(72, -m.degrees, 0, m.type) == 60, "Messiaen octave step down");
  }
}

void brickScenesAndPerf() {
  using B = brick::Button;
  auto project = std::make_unique<mt::Project>();
  project->reset();
  // Ensure tracks 0..15 are INT and PERF slots + XY axes have real effects assigned.
  for (int t = 0; t < mt::kTracks; ++t) project->tracks[t].out = mt::TrackOut::Int;
  project->perfMap[0] = static_cast<uint8_t>(mt::PerfFx::Repeat);
  project->perfMap[1] = static_cast<uint8_t>(mt::PerfFx::Filter);
  project->perfMap[4] = static_cast<uint8_t>(mt::PerfFx::Crush);
  project->perfXy[0] = static_cast<uint8_t>(mt::PerfFx::Filter);
  project->perfXy[1] = static_cast<uint8_t>(mt::PerfFx::Crush);
  project->perfDefaultDepths();

  LGFX lcd;
  require(lcd.begin(false, true), "headless lcd for brickScenesAndPerf");
  engine::begin(project.get());
  auto app = std::make_unique<ui::App>();
  app->begin(&lcd, project.get());
  brick::Controls ctl(*app, lcd);
  auto tap = [&](B b) {
    ctl.press(b, true);
    ctl.press(b, false);
  };

  // --- MIX -> SCENES ---
  app->setTab(ui::Tab::Mix);
  require(app->brickMixer() != nullptr, "MIX tab opens mixer");
  // Open MIX menu (X), move down to Scenes... (index 3 when PERF is off: Track controls, PERF pad, PERF XY, Scenes).
  tap(B::X);
  require(app->menu().isOpen(), "MIX X menu opened");
  for (int i = 0; i < 3; ++i) tap(B::Down);
  tap(B::A);
  require(app->brickScene() != nullptr, "Scenes opened from MIX menu");
  require(!app->brickScene()->brickSceneMaster() && app->curTrack() == 0, "SCENES starts on TRK1");

  // Edit TRK1 VOL in the edited scene (sceneB = 1 by default), then unset with Y.
  const int edScn = project->sceneB;
  tap(B::Up);
  require(mt::sceneTrkIsSet(project->scenes[edScn], 0, mt::kScnVol), "SCENES Up sets TRK1 lock");
  tap(B::Y);
  require(!mt::sceneTrkIsSet(project->scenes[edScn], 0, mt::kScnVol), "SCENES Y unsets TRK1 lock");

  // Move Right 8 times from TRK1 (0..7) -> lands on MASTER column.
  for (int i = 0; i < 8; ++i) tap(B::Right);
  require(app->brickScene()->brickSceneMaster(), "SCENES Right past TRK8 focuses MASTER");
  tap(B::Up);
  require(mt::sceneMstIsSet(project->scenes[edScn], 0), "SCENES Up on MASTER sets master lock");
  tap(B::Y);
  require(!mt::sceneMstIsSet(project->scenes[edScn], 0), "SCENES Y on MASTER unsets master lock");

  // One more Right wraps from MASTER to TRK9 (index 8).
  tap(B::Right);
  require(!app->brickScene()->brickSceneMaster() && app->curTrack() == 8, "SCENES Right from MASTER moves to TRK9");
  // R2 switches track param (VOL -> PAN); Up sets PAN lock on TRK9.
  tap(B::R2);
  tap(B::Up);
  require(mt::sceneTrkIsSet(project->scenes[edScn], 8, mt::kScnPan), "SCENES R2 switches to PAN and Up sets lock");
  // B exits SCENES back to MIX.
  tap(B::B);
  require(app->brickScene() == nullptr && app->brickMixer() != nullptr, "SCENES B exits back to MIX");

  // --- PERF PAD (8-pad) & XY PAD ---
  engine::postWait(engine::Cmd::StartStop);
  app->tick();
  require(app->status().playing, "transport playing for PERF test");

  app->openBrickPerfPad();
  require(app->brickPerfPadActive() && app->perf().on(), "PERF pad opened and PERF enabled");

  // Hold A -> Pad 1 (Repeat) active; Right moves crossfader while holding A; release A -> Pad 1 off.
  ctl.press(B::A, true);
  require(app->perf().isHeldSlot(0) && app->perf().heldCount() == 1, "PERF pad A holds slot 0");
  const uint8_t xf0 = project->xfade;
  tap(B::Right);
  require(project->xfade > xf0, "PERF pad Right moves crossfader while holding FX");
  ctl.press(B::A, false);
  require(!app->perf().isHeldSlot(0) && app->perf().heldCount() == 0, "PERF pad releasing A ends slot 0");

  // Select + B latches Pad 2 (Filter); releasing B keeps it held; next B tap unlatches it.
  ctl.press(B::Select, true);
  ctl.press(B::B, true);
  ctl.press(B::B, false);
  ctl.press(B::Select, false);
  require(app->perf().isHeldSlot(1) && app->perf().heldCount() == 1, "PERF pad Select+B latches slot 1");
  tap(B::B);
  require(!app->perf().isHeldSlot(1) && app->perf().heldCount() == 0, "PERF pad B tap unlatches slot 1");

  // L2 switches to Bank 5-8 -> A holds slot 4 (Crush).
  tap(B::L2);
  ctl.press(B::A, true);
  require(app->perf().isHeldSlot(4), "PERF pad L2 switches bank to 5-8 so A holds slot 4");
  ctl.press(B::A, false);
  require(!app->perf().isHeldSlot(4), "PERF pad releasing A ends slot 4");

  // R2 switches to XY Pad -> hold A + sweep D-pad activates XY axes; Y latches XY; B exits cleanly.
  tap(B::R2);
  require(app->brickXyPadActive() && !app->brickPerfPadActive(), "PERF pad R2 switches to XY pad");
  ctl.press(B::A, true);
  tap(B::Right);
  tap(B::Up);
  require(app->perf().heldCount() > 0, "XY pad A hold activates axis effects");
  ctl.press(B::A, false);
  require(app->perf().heldCount() == 0, "XY pad A release ends axis effects");
  tap(B::Y);
  require(app->perf().heldCount() > 0, "XY pad Y latches axis effects");
  tap(B::B);
  require(!app->brickXyPadActive() && app->perf().heldCount() == 0 && !app->perf().on(),
          "XY pad B exits, releases effects and turns PERF off");

  // Reopen PERF pad via MIX menu and verify Select + L2 also exits and turns PERF off.
  tap(B::X);
  tap(B::Down);
  tap(B::A);
  require(app->brickPerfPadActive() && app->perf().on(), "PERF pad reopened");
  ctl.press(B::Select, true);
  tap(B::L2);
  ctl.press(B::Select, false);
  require(!app->brickPerfPadActive() && !app->perf().on(), "PERF pad Select+L2 exits and turns PERF off");

  engine::postWait(engine::Cmd::Stop);
  app->tick();
}

void brickStepsAndSong() {
  using B = brick::Button;
  auto project = std::make_unique<mt::Project>();
  project->reset();
  project->tracks[0].gateMask = 0x0001u;  // only step 0 on
  LGFX lcd;
  require(lcd.begin(false, true), "headless lcd for brickStepsAndSong");
  engine::begin(project.get());
  auto app = std::make_unique<ui::App>();
  app->begin(&lcd, project.get());
  brick::Controls ctl(*app, lcd);
  auto tap = [&](B b) {
    ctl.press(b, true);
    ctl.press(b, false);
  };

  // --- TRACK -> INS -> Steps ---
  app->setTab(ui::Tab::Track);
  tap(B::R2);  // INS page
  for (int i = 0; i < 6; ++i) tap(B::Down);  // select Steps row (index 6)
  tap(B::A);                                 // enter Steps edit
  // Right moves cursor from 0 -> 1 without rotating the mask.
  tap(B::Right);
  require(project->tracks[0].gateMask == 0x0001u, "Steps Right moves cursor, does not rotate mask");
  // Up turns step 1 ON; Down turns step 1 OFF.
  tap(B::Up);
  require(project->tracks[0].gateMask == 0x0003u, "Steps Up sets current step ON");
  tap(B::Down);
  require(project->tracks[0].gateMask == 0x0001u, "Steps Down sets current step OFF");
  // Select + Right rotates the mask by +1 (bit 0 -> bit 1).
  ctl.press(B::Select, true);
  tap(B::Right);
  ctl.press(B::Select, false);
  require(project->tracks[0].gateMask == 0x0002u, "Steps Select+Right rotates mask");
  tap(B::B);

  // --- SONG PAT / FOL Up/Down edit direction ---
  app->setTab(ui::Tab::Song);
  tap(B::A);  // append slot 0 with pattern 0
  require(project->songLen == 1 && project->song[0] == 0, "SONG slot 0 created");
  tap(B::A);  // enter PAT edit
  tap(B::Up);
  require(project->song[0] == 1, "SONG PAT edit Up increments pattern");
  tap(B::Down);
  require(project->song[0] == 0, "SONG PAT edit Down decrements pattern");
  tap(B::B);

  // --- GRID Y-edit note axes: Left/Right = scale degree, Up/Down = octave ---
  app->setTab(ui::Tab::Grid);
  project->patterns[0].steps[0][0].note = 60;  // C4
  tap(B::Y);                                   // enter cell edit
  tap(B::Right);
  require(project->patterns[0].steps[0][0].note > 60 && project->patterns[0].steps[0][0].note < 72,
          "GRID Y-edit Right steps up by scale degree");
  tap(B::Left);
  require(project->patterns[0].steps[0][0].note == 60, "GRID Y-edit Left steps back down by scale degree");
  tap(B::Up);
  require(project->patterns[0].steps[0][0].note == 72, "GRID Y-edit Up steps up an octave");
  tap(B::Down);
  require(project->patterns[0].steps[0][0].note == 60, "GRID Y-edit Down steps down an octave");
  tap(B::B);

  // --- GRID Y-edit KIT (drum) axes: Left/Right = move lane, Up/Down = toggle lane ---
  mt::instrSetType(project->instruments[0], mt::InstrType::Kit);
  project->patterns[0].steps[0][0] = mt::Step{};
  mt::setLaneMask(project->patterns[0].steps[0][0], 0);
  tap(B::Y);
  tap(B::Right);  // move lane 0 -> 1 without toggling
  require(mt::laneMask(project->patterns[0].steps[0][0]) == 0, "GRID KIT Y-edit Right moves lane without toggling");
  tap(B::Up);     // toggle lane 1 ON
  require(mt::laneMask(project->patterns[0].steps[0][0]) == (1u << 1), "GRID KIT Y-edit Up toggles lane 1 ON");
  tap(B::Down);   // toggle lane 1 OFF
  require(mt::laneMask(project->patterns[0].steps[0][0]) == 0, "GRID KIT Y-edit Down toggles lane 1 OFF");
  tap(B::B);
}

void deckPanelTest() {
  auto project = std::make_unique<mt::Project>();
  project->reset();
  for (int t = 0; t < mt::kTracks; ++t) project->tracks[t].out = mt::TrackOut::Int;
  project->perfMap[0] = static_cast<uint8_t>(mt::PerfFx::Repeat);
  project->perfMap[1] = static_cast<uint8_t>(mt::PerfFx::Filter);
  project->perfXy[0] = static_cast<uint8_t>(mt::PerfFx::Filter);
  project->perfXy[1] = static_cast<uint8_t>(mt::PerfFx::Crush);
  project->perfDefaultDepths();

  LGFX lcd;
  require(lcd.begin(false, true, true), "headless deck canvas");
  require(lcd.deckCanvas() && lcd.deckPanels(), "deck canvas starts with panels visible");
  int tx = 0, ty = 0;
  require(lcd.mapToTracker(480, 320, tx, ty) && tx == 240 && ty == 160, "2x tracker touch mapping");
  require(!lcd.mapToTracker(1000, 100, tx, ty), "right panel outside tracker rect");

  engine::begin(project.get());
  auto app = std::make_unique<ui::App>();
  app->begin(&lcd, project.get());
  brick::DeckPanel deck(*app, lcd);

  // Start playback via PLAY button (970..1116, 10..68).
  require(deck.pointerDown(1, 1020, 35), "Deck PLAY button claimed");
  deck.pointerUp(1, 1020, 35);
  app->tick();
  require(app->status().playing, "Deck PLAY starts playback");

  // Multitouch PERF pads 0 and 1 simultaneously from GRID (PERF off!).
  require(!app->perf().on(), "PERF mode stays off while deck pads work");
  require(deck.pointerDown(10, 40, 720), "Deck PERF pad 0 down");
  require(deck.pointerDown(11, 160, 720), "Deck PERF pad 1 down simultaneously");
  require(app->perf().isHeldPad(0) && app->perf().isHeldPad(1) && app->perf().heldCount() == 2,
          "Deck multitouch holds 2 PERF pads simultaneously");
  deck.pointerUp(10, 40, 720);
  require(!app->perf().isHeldPad(0) && app->perf().isHeldPad(1), "Releasing finger 10 keeps finger 11 held");
  deck.pointerUp(11, 160, 720);
  require(app->perf().heldCount() == 0, "Releasing both fingers ends PERF pads");

  // Scene crossfader drag (x: 970..1270, y: 260..322).
  require(deck.pointerDown(2, 1256, 290), "Deck crossfader down");
  deck.pointerUp(2, 1256, 290);
  require(project->xfade == 127, "Deck crossfader drags to 127");

  // Side XY pad touch & release.
  require(deck.pointerDown(3, 1100, 550), "Deck XY pad down");
  require(app->perf().xyActive() && app->perf().heldCount() > 0, "Deck XY pad activates FX from GRID");
  deck.pointerUp(3, 1100, 550);
  require(!app->perf().xyActive() && app->perf().heldCount() == 0, "Deck XY pad up releases FX");
  require(deck.xyX() == 150 && deck.xyY() == 203, "Deck XY pad touch release recenters crosshair");

  // Switch right module to KNOBS (1124..1270, 338..376) and drag CUT fader (knob 0) near top.
  require(deck.pointerDown(4, 1180, 355), "Deck KNOBS tab");
  deck.pointerUp(4, 355, 355);
  require(deck.rightMode() == brick::DeckPanel::RightMode::Knobs, "Switched to KNOBS");
  project->instruments[0].cutoff = 10;
  require(deck.pointerDown(5, 1000, 435), "Deck CUT slider drag");
  deck.pointerUp(5, 1000, 435);
  require(project->instruments[0].cutoff >= 120, "Deck CUT slider updates instrument cutoff");

  // Switch bottom bar to MUTE (114..212, 646..680) and mute track 0.
  require(deck.pointerDown(6, 150, 660), "Deck MUTE tab");
  deck.pointerUp(6, 150, 660);
  require(deck.pointerDown(7, 40, 720), "Deck MUTE pad 0");
  deck.pointerUp(7, 40, 720);
  require(project->tracks[0].mute, "Deck MUTE pad toggles track 0 mute");

  // Toggle FULL mode (1124..1270, 142..200) and return via right-bar DECK pill (1242..1278, 310..490).
  require(deck.pointerDown(8, 1180, 170), "Deck FULL button");
  deck.pointerUp(8, 1180, 170);
  require(!lcd.deckPanels(), "FULL hides panels");
  require(lcd.mapToTracker(640, 400, tx, ty) && tx == 240 && ty == 160, "FULL 1200x800 touch mapping");
  require(deck.pointerDown(9, 1260, 400), "Right-bar DECK return pill");
  deck.pointerUp(9, 1260, 400);
  require(lcd.deckPanels(), "DECK pill restores panels");

  // Right analog stick + R3: switch KNOBS -> XY PAD, engage XY with stick, latch with R3,
  // release stick (stays active), click R3 to clear, click R3 again to switch to KNOBS,
  // flick right to select RES (knob 1), push up to raise reso.
  deck.rightStickClick();
  require(deck.rightMode() == brick::DeckPanel::RightMode::XyPad, "R3 toggles KNOBS -> XY PAD");
  deck.rightStickAxis(0, 24000);
  deck.rightStickAxis(1, -24000);
  require(app->perf().xyActive() && app->perf().heldCount() > 0, "Right stick engages Deck XY PAD");
  const int lockedX = deck.xyX();
  const int lockedY = deck.xyY();
  deck.rightStickClick();  // lock while deflected
  require(deck.xyLatched(), "R3 while deflected locks XY PAD");
  // Stick returning through intermediate positions toward center and moving elsewhere must NOT shift locked XY.
  deck.rightStickAxis(0, 12000);
  deck.rightStickAxis(1, -12000);
  deck.rightStickAxis(0, 0);
  deck.rightStickAxis(1, 0);
  deck.rightStickAxis(0, -28000);
  deck.rightStickAxis(1, 28000);
  require(app->perf().xyActive() && deck.xyX() == lockedX && deck.xyY() == lockedY,
          "Locked XY PAD stays frozen when right stick returns or moves");
  deck.rightStickAxis(0, 0);
  deck.rightStickAxis(1, 0);
  deck.rightStickClick();  // unlock
  require(!app->perf().xyActive() && !deck.xyLatched(), "Second R3 unlocks XY PAD");
  require(deck.xyX() == 150 && deck.xyY() == 203, "Unlocking XY PAD recenters crosshair");
  // Quick flick and instant snap to center must also recenter crosshair.
  deck.rightStickAxis(0, 32000);
  deck.rightStickAxis(1, -32000);
  require(deck.xyX() > 250 && deck.xyY() < 40, "Quick flick moves XY crosshair near corner");
  deck.rightStickAxis(0, 0);
  deck.rightStickAxis(1, 0);
  require(!app->perf().xyActive() && deck.xyX() == 150 && deck.xyY() == 203,
          "Releasing right stick snaps XY crosshair back to center");
  deck.rightStickClick();  // switch XY PAD -> KNOBS
  require(deck.rightMode() == brick::DeckPanel::RightMode::Knobs, "R3 switches XY PAD -> KNOBS");
  require(deck.selectedKnob() == 0, "Default selected knob is CUT (0)");
  deck.rightStickAxis(0, 28000);  // flick right -> RES (1)
  deck.rightStickAxis(0, 0);
  require(deck.selectedKnob() == 1, "Right stick flick selects RES knob (1)");
  project->instruments[0].reso = 20;
  deck.rightStickAxis(1, -30000);  // push up -> increase reso
  deck.sync();
  SDL_Delay(60);
  deck.sync();
  deck.rightStickAxis(1, 0);
  require(project->instruments[0].reso > 20, "Right stick vertical motion raises selected knob");

  // KNOBS effective value reflects live FX automation (e.g. FLT) while playing.
  project->instruments[0].cutoff = 100;
  for (int s = 0; s < project->patterns[0].length; ++s) {
    project->patterns[0].steps[0][s].fx[0] = {mt::Fx::FLT, 33};
  }
  bool modulated = false;
  require(deck.effectiveKnobValue(0, &modulated) == 33 && modulated,
          "Deck KNOBS reflects active FLT FX automation while playing");

  engine::postWait(engine::Cmd::Stop);
  app->tick();
  require(deck.effectiveKnobValue(0, &modulated) == 100 && !modulated,
          "Deck KNOBS returns to base instrument value when stopped");
}
}  // namespace

int main() {
  std::string dir = "/tmp/dtrk-nav-" + std::to_string(getpid());
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  setenv("DTRK_DATA", dir.c_str(), 1);
  SDL_setenv("DTRK_DATA", dir.c_str(), 1);
  setenv("DTRK_MIDI_OUT", "/dev/null", 1);
  try {
    textField();
    qwerty();
    keyboard();
    bank();
    pianoRoll();
    wtDrawNav();
    presetBrowser(dir);
    sampleEditorNav();
    envAttackStep();
    messiaenScales();
    brickScenesAndPerf();
    brickStepsAndSong();
    deckPanelTest();
    std::filesystem::remove_all(dir);
    std::puts("Spatial keyboard, caret editing, BANK tiles, Piano Roll/Automation/WtDraw/SampleEditor/ENV/SCENES/PERF/Steps/Song/DeckPanel D-pad and PresetBrowser header buttons OK");
    return 0;
  } catch (const std::exception& error) {
    std::filesystem::remove_all(dir);
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
}
