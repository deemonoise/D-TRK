#include "audio/audio.h"
#include "brick_runtime.h"
#include "engine/engine.h"
#include "fx_info.h"
#include "hw/sdcard.h"
#include "link/bank_client.h"
#include "sample_set.h"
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
#include "ui/wt_draw.h"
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
    std::filesystem::remove_all(dir);
    std::puts("Spatial keyboard, caret editing, BANK tiles, Piano Roll/Automation/WtDraw/SampleEditor/ENV D-pad and PresetBrowser header buttons OK");
    return 0;
  } catch (const std::exception& error) {
    std::filesystem::remove_all(dir);
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
}
