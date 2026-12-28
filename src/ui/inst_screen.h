#pragma once
#include "bounce_dialog.h"
#include "model.h"
#include "mutate.h"
#include "param_list.h"
#include "preset_browser.h"
#include "rec_dialog.h"
#include "sample_editor.h"
#include "sample_extract_dialog.h"
#include "sample_picker.h"
#include "screen.h"
#include "syn_wave_preview.h"
#include "wt_make_dialog.h"
#include "wt_picker.h"

namespace ui {

// Instrument editor. Shift+turn (or a tap on the header arrows) = instrument -+1; entering the tab
// selects the instrument of App::curTrack(). PREVIEW (tap, or a long press) plays C4 for 300 ms.
// PRESET (tap, or Shift + long press): LOAD / SAVE menu, then the PresetBrowser over the list.
// On the SMPL page that menu is SAMPLE: Chop, Add slice (Shift on the click: at a transient), Delete
// slice, Clear slices (confirm), Load / Save preset; A tap / Shift + A tap = next / previous marker.
// PRESET menu (not on a KIT): also Mutate 15 / 30 / 60 % (mutateSlot: filter, envelopes, macros of
// this instrument, seeded by esp_random) and Undo mutate (one step, this instrument only).
// Name: click to edit, turn = character, Shift+turn = position.
// Pages (tab bar under the header, or turning past the first / last row, wrapping): MAIN, ENV (with an
// ADSR graph), the type's own (OSC / SMPL / FM / DRUM / LOFI / RES; SYNTH: OSC and MOD), FILT, LFO. The page is
// kept across instruments and type changes (SYNTH MOD -> the type page of the others).
// SAMPLE type page: SampleEditor (waveform with markers, zoom, slices, the sample rows). Its SAMPLE menu
// starts with Record... (RecDialog over the work area); leaving the screen while a take runs = STOP.
// Save one-shot... (PRESET menu; SAMPLE: the SAMPLE menu): BounceDialog over the work area; on a KIT
// (PRESET: Load, Save one-shot...) it bakes the INST lanes into samples.
// FM: machine, macros (DECAY..CONTOUR), SAT; ADSR rows grey where the machine ignores them.
// DRUM: machine, macros named per machine (grey "-" where unused); ADSR, mode and glide grey.
// LOFI: machine (BYTE / APC), Formula (BYTE: the library formula by name, turn = next / previous,
// wrapping, loads its default A B C; grey on APC), Sync (BYTE: t from the tempo, LOOP in steps; grey on
// APC), macros named per machine (grey "-" where unused; BYTE: A B C grey where the formula does not read
// them). ADSR, mode and glide as CHIP.
// SYNTH: six pages, MAIN / ENV / OSC / MOD / FILT / LFO. OSC: Osc1, Table1, Shape1 (SHP1), Osc2, Table2,
// Shape2 (SHP2), Semi2, Detune (DET), Sync, Mix (MIX), Phase mode, Phase1/2 and View. MOD: Sub,
// Sub wave/oct, Noise, Ring, Fold, Env target/amt, Env atk/dec and View. OSC shows both sources and
// their mix; MOD shows the result before filter/ADSR. MODEL C4 is a local HOLD/LIVE preview, not a
// capture of playing voices. A click / tap on a Table row opens WtPicker; missing tables are red.
// STRING: MAIN / ENV / RES / FILT / LFO. RES: Model, Damp (as T60), Bright, Struct, Position (%), Excite
// (CLICK at 0, else the burst in ms). ADSR, mode and glide as SYNTH. The Filter row skips COMB.
// Filter and LFO rows on every type, after the type's own (CHIP / SAMPLE: no macro LFO targets).
// KIT: three pages, MAIN (Name, Type, Dly send), LN1-8 and LN9-16 (lanes 1-8 / 9-16): per lane Src (SAMPLE / INST), then SAMPLE:
// Sample, Volume, Pitch, Decay, Note; INST: Instr (red when it is a KIT), Note. The other mode's rows
// are hidden. Lane notes stay unique: Note skips notes other lanes hold. No KIT presets.
class InstScreen : public Screen {
 public:
  explicit InstScreen(App& app);
  void onEnter() override;
#ifdef DTRK_BRICK
  bool blocksTabChange() const override { return list_.editing() || editor_.editing() || presets_.isOpen() || wt_.isOpen() || samplePicker_.isOpen() || wtMake_.isOpen() || extract_.isOpen() || bounce_.isOpen(); }
#endif
  void onLeave() override;
  // The track buttons play slices (sample editor page): no hold-button volume then.
  bool buttonsBusy() const;
  void onProjectReplaced() override;
  void dropMutateUndo() { mut_.slot = -1; }  // Dice SOUNDS rewrote the instruments
  void onInput(const hw::InputEvent& ev) override;
  void onPage(int d) override;
  void onBack() override;
  bool onPlay() override;  // the table picker's WT import: Play previews the file
  void onATap(bool shift) override;
  void onTouch(const TouchEvent& ev) override;
  void draw(LGFX_Sprite& s, int y0, int h) override;
  bool wantsRawTouch() const override { return !recShown() && wt_.drawOpen(); }
  bool wantsHDrag() const override {
    return !recShown() &&
           (wt_.drawOpen() || (!presets_.isOpen() && !wt_.isOpen() && !samplePicker_.isOpen() && !wtMake_.isOpen() && !extract_.isOpen() && !bounce_.isOpen() && onEditor()));
  }
  // Track button n: on the sample editor plays slices (see SampleEditor::playSlice). False = not taken.
  bool trackKey(int n, bool shift);
  // MIDI knobs: page = Page (logical). No learn on the sample editor, KIT lane pages (labels repeat per lane),
  // the LFO page (its rows edit the LFO selected here), Name (the cursor's character), Type (a sweep
  // resets the type's fields, typeSnap_ is this screen's) or an instrument other than the current
  // track's (see onTrackInstr).
  bool knobRow(int& page, const char*& label) override;
  bool onTrackInstr() const;  // the shown instrument is App::curTrack()'s
  bool knobBusy(int track) override;  // the shown instrument with an edit, browser or dialog open
  bool knobTurn(int track, int page, const char* label, int delta, char* val, int n) override;

 private:
  bool recShown() const;  // App's REC window in its SAMPLE mode: it has the work area
  // Rows of every type first, then the type's own. Plain ints: they are added across groups.
  static constexpr int kName = 0, kType = 1, kVol = 2, kTranspose = 3, kFine = 4, kMode = 5, kGlide = 6,
                       kSend = 7, kRsend = 8, kAttack = 9, kDecay = 10, kSustain = 11, kRelease = 12,
                       kVelCut = 13, kVelMac = 14, kCommon = 15;
  static constexpr int kMainRows = 9;  // MAIN = [0, 9), ENV = [9, kCommon)
  static constexpr int kWave = kCommon, kDuty = kCommon + 1, kPwmRate = kCommon + 2, kPwmDepth = kCommon + 3,
                       kChipStep = kCommon + 4, kChipRows = kCommon + 5;
  static constexpr int kMachine = kCommon, kMac0 = kCommon + 1, kMacRows = kMac0 + mt::kFmParams;  // FM A..H
  // DRUM: Machine (kMachine) is the group (KICK, SNARE, ...), then its Model, then the macros.
  static constexpr int kDrumModel = kCommon + 1, kDrumMac0 = kCommon + 2, kDrumRows = kDrumMac0 + mt::kFmMacros;
  static constexpr int kFmRows = kMacRows;  // OVER is parameter H; no second saturation control
  // LOFI: Machine (kMachine), Formula, Sync, then the macros.
  static constexpr int kFormula = kCommon + 1, kLofiSync = kCommon + 2, kLofiMac0 = kCommon + 3,
                       kLofiRows = kLofiMac0 + mt::kFmMacros;
  // SYNTH: OSC page rows, then MOD page rows.
  static constexpr int kOsc1 = kCommon, kTable1 = kCommon + 1, kShape1 = kCommon + 2, kOsc2 = kCommon + 3,
                       kTable2 = kCommon + 4, kShape2 = kCommon + 5, kSemi = kCommon + 6, kDetune = kCommon + 7,
                       kSync = kCommon + 8, kMix = kCommon + 9, kPhaseMode = kCommon + 10,
                       kPhase1 = kCommon + 11, kPhase2 = kCommon + 12, kOscView = kCommon + 13, kSynOscRows = 14;
  static constexpr int kSub = kOsc1 + kSynOscRows, kSubWave = kSub + 1, kSubOct = kSub + 2,
                       kNoise = kSub + 3, kRing = kSub + 4, kFold = kSub + 5, kEnvTarget = kSub + 6,
                       kSenv = kSub + 7, kEAtk = kSub + 8, kEDec = kSub + 9, kSatType = kSub + 10, kSatLevel = kSub + 11, kModView = kSub + 12,
                       kSynRows = kSub + 13;
  // STRING: one RES page.
  static constexpr int kStrModel = kCommon, kStrDamp = kCommon + 1, kStrBright = kCommon + 2,
                       kStrStruct = kCommon + 3, kStrPos = kCommon + 4, kStrExc = kCommon + 5,
                       kStringRows = kCommon + 6;
  // Filter and LFO: after the type's own rows (index = the type's row count + tail row).
  static constexpr int kFltMode = 0, kCutoff = 1, kReso = 2, kFEnv = 3, kFAtk = 4, kFDec = 5, kKeytrack = 6,
                       kLfoSel = 7, kLfoWave = 8, kLfoSync = 9, kLfoRetrig = 10, kLfoRate = 11, kLfoDepth = 12,
                       kLfoDest = 13, kLfoFormula = 14, kLfoA = 15, kTailRows = 16;
  // tail: FILT = [0, 7) (drive and crush are the track's, TRACK -> INS), LFO
  static constexpr int kFiltRows = 7;
  // KIT: MAIN rows, then kLaneRows per lane.
  static constexpr int kKitMain = 4;  // Name, Type, Send, Rvb send
  static constexpr int kLaneSrc = 0, kLaneSample = 1, kLaneInstr = 2, kLaneVol = 3, kLanePitch = 4,
                       kLaneDecay = 5, kLaneNote = 6, kLaneRows = 7;
  static constexpr int kKitRows = kKitMain + mt::kKitLanes * kLaneRows;
  // Logical pages; kPgType2 (SYNTH MOD) only on SYNTH and KIT, so the others have one page less. KIT: MAIN,
  // kPgType (lanes 1-8) and kPgType2 (lanes 9-16) only.
  enum Page : int { kPgMain, kPgEnv, kPgType, kPgType2, kPgFilt, kPgLfo, kPgMatrix };
  static constexpr int kHeaderH = 28;
  static constexpr int kPageBarH = 24;
  static constexpr int kListRows = (kAreaH - kHeaderH - kPageBarH) / ParamList::kRowH;
  // ENV page ADSR graph, right of the values; y from the list top.
  static constexpr int kEnvX0 = 280, kEnvX1 = 470, kEnvY0 = 8, kEnvY1 = 112;
  static constexpr int kEnvHold = 30;  // sustain plateau width
  // SYNTH waveform model, right of the values (table names reach x336); y from list top.
  static constexpr int kWaveX = 336, kWaveY = 8, kWaveW = 128, kWaveH = 152, kWaveToggleH = 24;
  static constexpr int kNameLen = 8;
  static constexpr int kPreviewNote = 60;
  // Header hit areas: left arrow, right arrow, PRESET and PREVIEW buttons.
  static constexpr int kLeftX1 = 48;
  static constexpr int kRightX0 = 280, kRightX1 = 320;
  static constexpr int kPresetX0 = 328, kPresetX1 = 392;
  static constexpr int kPrevX0 = 400, kPrevX1 = 472;

  mt::Instrument& inst();
  void setType(mt::InstrType v);  // under the lock (a ParamList edit)
  const mt::Instrument& inst() const;
  void changeInstr(int d);
  void syncParams();  // rows of the current type
  Param* typeRows() { return rowsOf(shown_); }  // row array of the current type
  Param* rowsOf(mt::InstrType t);
  static int countOf(mt::InstrType t);
  // The rows page (Page) shows for type t, nullptr when none (no such page, the sample editor, KIT LANES).
  Param* rowsFor(mt::InstrType t, int page, int& count);
  bool onEditor() const { return shown_ == mt::InstrType::Sample && page_ == kPgType; }
  bool synth() const { return shown_ == mt::InstrType::Synth; }
  bool kit() const { return shown_ == mt::InstrType::Kit; }
  int pageCount() const { return kit() ? 3 : (synth() ? 7 : 6); }
  void initKit();
  static constexpr int kLanesPerPage = 8;
  int firstLane() const { return page_ == kPgType2 ? kLanesPerPage : 0; }  // KIT lane page's first lane
  // Rows of lanes first .. first + 7 (their modes) into kitShown_; keep: scroll stays
  void buildLanes(int first, bool keep);
  int pageW() const { return kScreenW / pageCount(); }
  int physPage() const;                // tab index of page_
  int logicalPage(int phys) const;     // Page of a tab index
  void showPage(int phys, bool bar);  // tab index, wraps; bar: the page bar keeps the cursor, else the first row
  int tableOsc() const;                // SYNTH OSC page on a Table row: its oscillator, else -1
  int kitSampleLane(int row) const;    // KIT lane page on a Sample row: its lane 0..15, else -1
  bool viewRow(int row) const;          // the local HOLD/LIVE action on OSC / MOD
  void drawPageBar(LGFX_Sprite& s, int y);
  void drawEnv(LGFX_Sprite& s, int y);  // ADSR graph, y = list top
  void drawOsc(LGFX_Sprite& s, int y);  // SYNTH OSC/MOD waveform model
  void initTail(Param* t);  // t = &rows[type's row count]
  void initMatrix();
  int modSel_ = 0;
  Param matrix_[6];
  void relabel();           // DRUM / LOFI macro labels of the current machine
  void leaveEdit();
  void fixNames();  // empty name -> INSn
  bool nameEdit() const { return page_ == kPgMain && list_.editing() && list_.sel() == kName; }
  void preview();
  void presetMenu();
  void openMutateMenu(bool refresh = false);
  int mutateStrength_ = 30;
  void mutate(int strength);  // mutateSlot under the lock, toast, preview
  void undoMutate();
  void afterPresets();  // the browser closed: the type may have changed
  void openTables(int osc);
  void openSamplePicker(int lane);

  App& app_;
  Param chip_[kChipRows + kTailRows];
  Param sample_[kCommon + kTailRows];  // the type page is editor_
  Param fm_[kFmRows + kTailRows];
  Param drum_[kDrumRows + kTailRows];
  Param lofi_[kLofiRows + kTailRows];
  Param syn_[kSynRows + kTailRows];
  Param string_[kStringRows + kTailRows];
  Param kit_[kKitRows];       // every KIT row
  Param kitShown_[kKitRows];  // a lane page: the rows of each lane's mode
  mt::InstrType shown_ = mt::InstrType::Chip;
  ParamList list_{kAreaY + kHeaderH + kPageBarH};
  int page_ = kPgMain;
  PresetBrowser presets_{app_};
  WtPicker wt_{app_};
  SamplePicker samplePicker_{app_};
  SampleExtractDialog extract_{app_};
  WtMakeDialog wtMake_{app_};
  BounceDialog bounce_{app_};  // Save one-shot...
  int instr_ = 0;
  int lfoSel_ = 0;  // LFO page: which of the 4 LFOs the rows edit
  mt::Instrument typeSnap_;     // the instrument as it was in the type being left (setType)
  int typeSnapInstr_ = -1;      // whose copy typeSnap_ is, -1 = none
  mt::MutateUndo mut_;          // the last Mutate (slot -1 = none); dropped on load / New, refused once the slot is edited
  int y0_ = kAreaY;
  int namePos_ = 0;
  SynWavePreview wave_;
  SampleEditor editor_{app_, kAreaY + kHeaderH + kPageBarH};
};

}  // namespace ui
