#include "inst_screen.h"
#include "mod_matrix.h"
#include "ui_context.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <esp_random.h>
#include "app.h"
#include "page_bar.h"
#include "audio/audio.h"
#include "link/bank_client.h"
#include "bytebeat_lib.h"
#include "name_edit.h"
#include "note_name.h"
#include "sample_set.h"
#include "synth_drum_machines.h"
#include "synth_fm_machines.h"
#include "synth_lofi.h"
#include "wt_builtin.h"
#include "wt_mip.h"
#include "synth_syn_calibration.h"
#include "ui_controls.h"

namespace ui {
namespace {
static_assert(ParamList::kValueX+31*kCharW<=kScreenW-16,"FM value text fits before scroll marks");

const char* const matrixDepthNames[] = {"M01 depth", "M02 depth", "M03 depth", "M04 depth", "M05 depth", "M06 depth", "M07 depth", "M08 depth"};
int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void envMilliseconds(unsigned ms, char* o, int n) {
  if (ms < 1000) snprintf(o, n, "%u ms", ms);
  else snprintf(o, n, "%u.%u s", ms / 1000, ms % 1000 / 100);
}
void envTime(uint8_t v, char* o, int n) { envMilliseconds(mt::envTimeMs(v), o, n); }
uint16_t ampTimeMs(const mt::Instrument& m, uint8_t v, bool attack) {
  return m.type == mt::InstrType::Synth
             ? (attack ? mt::synAttackMs(v) : mt::synDecaySpanMs(v)) : mt::envTimeMs(v);
}
void ampTime(const mt::Instrument& m, uint8_t v, bool attack, char* o, int n) {
  envMilliseconds(ampTimeMs(m, v, attack), o, n);
}

}  // namespace

InstScreen::InstScreen(App& app) : app_(app) {
  Param* const sets[] = {chip_, sample_, fm_, drum_, syn_, string_, lofi_};
  for (Param* p : sets) {
    p[kName] = {"Name", [this](char* o, int n) { snprintf(o, n, "%s", inst().name); },
                [this](int d) { editNameChar(inst().name, kNameLen, namePos_, d); }};
    p[kType] = {"Type",
                [this](char* o, int n) {
                  // Slot 7: a former type (never shown: it loads as CHIP).
                  static const char* const kNames[] = {"CHIP", "SAMPLE", "FM", "DRUM", "SYNTH", "KIT", "LOFI", "", "STRING"};
                  static_assert(sizeof(kNames) / sizeof(kNames[0]) == static_cast<int>(mt::InstrType::Count), "type names");
                  const int t = static_cast<int>(inst().type);
                  snprintf(o, n, "%s", kNames[t < static_cast<int>(mt::InstrType::Count) ? t : 0]);
                },
                [this](int d) {
                  const int k = clampi(mt::instrTypePos(inst().type) + d, 0, mt::kInstrTypesUi - 1);
                  setType(mt::instrTypeAt(k));
                }};
    p[kVol] = {"Volume", [this](char* o, int n) { snprintf(o, n, "%u", inst().vol); },
               [this](int d) { inst().vol = static_cast<uint8_t>(clampi(inst().vol + d, 0, 127)); }};
    p[kTranspose] = {"Transpose", [this](char* o, int n) { snprintf(o, n, "%+d", inst().transpose); },
                     [this](int d) { inst().transpose = static_cast<int8_t>(clampi(inst().transpose + d, -24, 24)); }};
    p[kFine] = {"Fine", [this](char* o, int n) { snprintf(o, n, "%+d ct", inst().fine); },
                [this](int d) { inst().fine = static_cast<int8_t>(clampi(inst().fine + d, -50, 50)); }};
    p[kAttack] = {"Attack", [this](char* o, int n) { ampTime(inst(), inst().attack, true, o, n); },
                  [this](int d) {
                    inst().attack = mt::stepTimeParam(inst().attack, d, [this](uint8_t v) { return ampTimeMs(inst(), v, true); });
                  }};
    p[kDecay] = {"Decay", [this](char* o, int n) { ampTime(inst(), inst().decay, false, o, n); },
                 [this](int d) {
                   inst().decay = mt::stepTimeParam(inst().decay, d, [this](uint8_t v) { return ampTimeMs(inst(), v, false); });
                 }};
    p[kSustain] = {"Sustain", [this](char* o, int n) { snprintf(o, n, "%d%%", (inst().sustain * 100 + 63) / 127); },
                   [this](int d) { inst().sustain = static_cast<uint8_t>(clampi(inst().sustain + d, 0, 127)); }};
    p[kRelease] = {"Release", [this](char* o, int n) { ampTime(inst(), inst().release, false, o, n); },
                   [this](int d) {
                     inst().release = mt::stepTimeParam(inst().release, d, [this](uint8_t v) { return ampTimeMs(inst(), v, false); });
                   }};
    p[kMode] = {"Mode", [this](char* o, int n) { snprintf(o, n, "%s", inst().mono ? "MONO" : "POLY"); },
                [this](int d) { inst().mono = d > 0; }};
    p[kGlide] = {"Glide",
                 [this](char* o, int n) {
                   if (inst().glide) snprintf(o, n, "%u ms", inst().glide * 4u);
                   else snprintf(o, n, "OFF");
                 },
                 [this](int d) { inst().glide = static_cast<uint8_t>(clampi(inst().glide + d, 0, 255)); },
                 [this] { return !inst().mono; }};
    p[kRsend] = {"Rvb send", [this](char* o, int n) { snprintf(o, n, "%u", inst().rsend); },
                 [this](int d) { inst().rsend = static_cast<uint8_t>(clampi(inst().rsend + d, 0, 127)); }};
    // Velocity: 64 changes nothing; full depth moves the cutoff +-6 octaves / DECAY +-63 at 127 / 0.
    p[kVelCut] = {"Vel>Cut", [this](char* o, int n) { snprintf(o, n, "%+d", inst().velCut); },
                  [this](int d) { inst().velCut = static_cast<int8_t>(clampi(inst().velCut + d, -64, 63)); },
                  [this] { return inst().fltMode == static_cast<uint8_t>(mt::FltMode::Off); }};
    p[kVelMac] = {"Vel>Dec", [this](char* o, int n) { snprintf(o, n, "%+d", inst().velMac); },
                  [this](int d) { inst().velMac = static_cast<int8_t>(clampi(inst().velMac + d, -64, 63)); },
                  [this] { return inst().type == mt::InstrType::Chip || inst().type == mt::InstrType::Sample; }};
    p[kSend] = {"Dly send", [this](char* o, int n) { snprintf(o, n, "%u", inst().send); },
                [this](int d) { inst().send = static_cast<uint8_t>(clampi(inst().send + d, 0, 127)); }};
  }
  string_[kVelMac].label = "Vel>Dmp";  // STRING: velocity moves DAMP (the DECAY slot)
  chip_[kWave] = {"Wave", [this](char* o, int n) { mt::chipWaveName(inst().wave, o, n); },
                  [this](int d) { inst().wave = static_cast<uint8_t>(clampi(inst().wave + d, 0, mt::kWaveCount - 1)); }};
  auto notPulse = [this] { return !mt::waveHasDuty(inst().wave); };
  chip_[kDuty] = {"Duty", [this](char* o, int n) { snprintf(o, n, "%u%%", inst().duty); },
                  [this](int d) { inst().duty = static_cast<uint8_t>(clampi(inst().duty + d, 1, 99)); }, notPulse};
  chip_[kPwmRate] = {"PWM rate", [this](char* o, int n) { snprintf(o, n, "%u", inst().pwmRate); },
                     [this](int d) { inst().pwmRate = static_cast<uint8_t>(clampi(inst().pwmRate + d, 0, 127)); },
                     notPulse};
  chip_[kPwmDepth] = {"PWM depth", [this](char* o, int n) { snprintf(o, n, "%u%%", inst().pwmDepth); },
                      [this](int d) { inst().pwmDepth = static_cast<uint8_t>(clampi(inst().pwmDepth + d, 0, 49)); },
                      notPulse};
  chip_[kChipStep] = {"Step", [this](char* o, int n) { snprintf(o, n, "%s", inst().chipStep ? "ON" : "OFF"); },
                      [this](int d) { inst().chipStep = d > 0; }};
  auto isTone = [this] { return inst().machine == static_cast<uint8_t>(mt::FmMachine::Tone) ||
                                inst().machine == static_cast<uint8_t>(mt::FmMachine::Toy); };
  auto drum = [this] { return !mt::fmGated(inst().machine); };
  fm_[kAttack].dim = drum;
  fm_[kDecay].dim = [] { return true; };  // the DECAY macro replaces it
  fm_[kSustain].dim = [] { return true; };  // sustain is part of the machine, not this shared ADSR
  fm_[kRelease].dim = drum;
  fm_[kMode].dim = [isTone] { return !isTone(); };
  fm_[kGlide].dim = [this, isTone] { return !inst().mono || !isTone(); };
  fm_[kMachine] = {"Machine",
                   [this](char* o, int n) { snprintf(o, n, "%s", mt::fmMachineName(inst().machine)); },
                   [this](int d) {
                     const int v = clampi(inst().machine + d, 0, static_cast<int>(mt::FmMachine::Count) - 1);
                     if (v != inst().machine) mt::fmSetMachine(inst(), static_cast<uint8_t>(v));
                   }};
  auto macroEdit = [this](int k) {
    return [this, k](int d) { inst().macro[k] = static_cast<uint8_t>(clampi(inst().macro[k] + d, 0, 127)); };
  };
  auto macroNum = [this](int k) {
    return [this, k](char* o, int n) { snprintf(o, n, "%u", inst().macro[k]); };
  };
  for (int k = 0; k < mt::kFmParams; ++k) {
    fm_[kMac0 + k] = {"", [this, k](char* o, int n) { mt::formatFmParam(inst().machine,k,inst().fmParam[k],o,n); },
                        [this, k](int d) { inst().fmParam[k]=mt::fmParamStep(inst().machine,k,inst().fmParam[k],d); },
                        [this, k] { return !*mt::fmParamName(inst().machine, k); }};
    if(k==4)fm_[kMac0+k].hint=[this]() -> const char* {
      return inst().machine==static_cast<uint8_t>(mt::FmMachine::Chord)?"Base intervals; BAL changes voicing":nullptr;
    };
  }
  // DRUM: the machine shapes the whole sound; DECAY is a number (its range differs per machine).
  auto always = [] { return true; };
  for (int r : {kAttack, kDecay, kSustain, kRelease, kMode, kGlide}) drum_[r].dim = always;
  // Machine = the group, Model = the machine in it; both wrap around and load the machine's macros.
  auto wrap = [](int v, int n) { return ((v % n) + n) % n; };
  drum_[kMachine] = {"Machine",
                     [this](char* o, int n) { snprintf(o, n, "%s", mt::drumGroupName(mt::drumGroupOf(inst().machine))); },
                     [this, wrap](int d) {
                       const int g = wrap(mt::drumGroupOf(inst().machine) + d, mt::drumGroupCount());
                       const uint8_t v = mt::drumMachineAt(g, 0);
                       if (v != inst().machine) mt::drumSetMachine(inst(), v);
                     }};
  drum_[kDrumModel] = {"Model",
                       [this](char* o, int n) {
                         const uint8_t m = inst().machine;
                         snprintf(o, n, "%s", mt::drumModelName(mt::drumGroupOf(m), mt::drumModelOf(m)));
                       },
                       [this, wrap](int d) {
                         const int g = mt::drumGroupOf(inst().machine);
                         const uint8_t v = mt::drumMachineAt(g, wrap(mt::drumModelOf(inst().machine) + d, mt::drumModelCount(g)));
                         if (v != inst().machine) mt::drumSetMachine(inst(), v);
                       }};
  for (int k = 0; k < mt::kFmMacros; ++k)
    drum_[kDrumMac0 + k] = {"-", macroNum(k), macroEdit(k), [this, k] { return !*mt::drumMacroName(inst().machine, k); }};
  // LOFI: ADSR, mode and glide as CHIP. A machine change loads its default macros.
  lofi_[kMachine] = {"Machine",
                     [this](char* o, int n) { snprintf(o, n, "%s", mt::lofiMachineName(inst().machine)); },
                     [this](int d) {
                       const int v = clampi(inst().machine + d, 0, static_cast<int>(mt::LofiMachine::Count) - 1);
                       if (v != inst().machine) mt::lofiSetMachine(inst(), static_cast<uint8_t>(v));
                     }};
  auto notByte = [this] { return inst().machine != static_cast<uint8_t>(mt::LofiMachine::Byte); };
  lofi_[kFormula] = {"Formula",
                     [this](char* o, int n) { snprintf(o, n, "%s", mt::byteFormula(inst().lofiFormula).name); },
                     [this](int d) {
                       const int c = mt::byteFormulaCount();
                       inst().lofiFormula = static_cast<uint8_t>(((inst().lofiFormula + d) % c + c) % c);
                       mt::lofiLoadFormulaDefaults(inst());  // A B C jump to the formula's (not on load)
                     },
                     notByte};
  lofi_[kLofiSync] = {"Sync", [this](char* o, int n) { snprintf(o, n, "%s", inst().lofiSync ? "ON" : "OFF"); },
                      [this](int d) { inst().lofiSync = d > 0; }, notByte};
  for (int k = 0; k < mt::kFmMacros; ++k)
    lofi_[kLofiMac0 + k] = {"-", macroNum(k), macroEdit(k), [this, k, notByte] {
                              if (!*mt::lofiMacroName(inst().machine, k)) return true;
                              // BYTE A B C: grey when the formula does not read the variable.
                              return k < 3 && !notByte() && !(mt::byteUses(mt::byteCode(inst().lofiFormula)) >> k & 1);
                            }};
  // BYTE LOOP under SYNC: the loop length in steps.
  lofi_[kLofiMac0 + 4].format = [this](char* o, int n) {
    const mt::Instrument& m = inst();
    const uint8_t v = m.macro[4];
    if (m.machine != static_cast<uint8_t>(mt::LofiMachine::Byte) || !m.lofiSync) snprintf(o, n, "%u", v);
    else if (!v) snprintf(o, n, "OFF");
    else snprintf(o, n, "%d st", mt::lofiLoopSteps(v));
  };
  // SYNTH: ADSR, mode and glide as CHIP. Oscillator k rows, then the shared ones.
  syn_[kMode] = {"Mode",
                 [this](char* o, int n) {
                   const auto& m = inst();
                   snprintf(o, n, "%s", m.synAcid ? "ACID" : m.mono ? "MONO" : "POLY");
                 },
                 [this](int d) {
                   auto& m = inst();
                   const int current = m.synAcid ? 2 : m.mono ? 1 : 0;
                   const int mode = clampi(current + d, 0, 2);
                   m.synAcid = mode == 2;
                   m.mono = mode != 0;
                 },
                 {}, {}, [] { return "ACID: MONO, VELOCITY 110+ ACCENTS"; }};
  syn_[kGlide].dim = [this] { return !inst().mono && !inst().synAcid; };
  auto hyper = [this] { return inst().synOsc[0] == static_cast<uint8_t>(mt::SynOsc::HyperSaw); };
  for (int k = 0; k < 2; ++k) {
    const int base = k ? kOsc2 : kOsc1;
    const int shapeRow = k ? kShape2 : kShape1;
    syn_[base] = {k ? "Osc2" : "Osc1",
                  [this, k](char* o, int n) {
                    static const char* const kNames[] = {"SAW", "SQR", "TRI", "WT", "SIN", "HSAW"};
                    static_assert(sizeof(kNames) / sizeof(kNames[0]) == static_cast<int>(mt::SynOsc::Count), "osc names");
                    const uint8_t v = inst().synOsc[k];
                    snprintf(o, n, "%s", kNames[v < static_cast<uint8_t>(mt::SynOsc::Count) ? v : 0]);
                  },
                  [this, k](int d) {
                    mt::Instrument& m = inst();
                    const bool wasHyper = m.synOsc[0] == static_cast<uint8_t>(mt::SynOsc::HyperSaw);
                    // UI order is independent of the IDs stored in projects (WT=3, SIN=4).
                    static constexpr mt::SynOsc kOrder[] = {
                        mt::SynOsc::Saw, mt::SynOsc::Square, mt::SynOsc::Tri, mt::SynOsc::Sine, mt::SynOsc::Wt,
                        mt::SynOsc::HyperSaw};
                    static_assert(sizeof(kOrder) / sizeof(kOrder[0]) == static_cast<int>(mt::SynOsc::Count), "osc order");
                    int pos = 0;
                    for (int i = 0; i < static_cast<int>(mt::SynOsc::Count); ++i)
                      if (static_cast<uint8_t>(kOrder[i]) == m.synOsc[k]) pos = i;
                    const int count = static_cast<int>(mt::SynOsc::Count) - k;
                    m.synOsc[k] = static_cast<uint8_t>(kOrder[clampi(pos + d, 0, count - 1)]);
                    if (!k && !wasHyper && m.synOsc[0] == static_cast<uint8_t>(mt::SynOsc::HyperSaw)) {
                      m.macro[mt::kMacShp1] = 127;
                      if (m.synEnvDest > static_cast<uint8_t>(mt::SynEnvDest::Fold)) m.synEnvDest = 0;
                    }
                    // A wavetable osc without a table would be silent: start from the first built-in.
                    if (m.synOsc[k] == static_cast<uint8_t>(mt::SynOsc::Wt) && !m.synWt[k][0])
                      strlcpy(m.synWt[k], mt::wtBuiltinName(0), sizeof(m.synWt[k]));
                  }, [hyper, k] { return k && hyper(); }};
    auto notWt = [this, k, hyper] { return (k && hyper()) || inst().synOsc[k] != static_cast<uint8_t>(mt::SynOsc::Wt); };
    // No edit: a click / tap opens WtPicker (see onInput / onTouch).
    syn_[base + 1] = {k ? "Table2" : "Table1",
                      [this, k](char* o, int n) { snprintf(o, n, "%s", inst().synWt[k][0] ? inst().synWt[k] : "-"); },
                      nullptr, notWt,
                      [this, k, notWt] {
                        if (notWt()) return false;
                        return !inst().synWt[k][0] || !audio::wtCached(inst().synWt[k]);
                      }};
    syn_[shapeRow] = {k ? "Shape2" : "Shape1", [this, k, hyper](char* o, int n) {
                        if (!k && hyper()) snprintf(o, n, "%.1f saws", mt::synHyperDensity(inst().macro[mt::kMacShp1] / 127.f));
                        else snprintf(o, n, "%u", inst().macro[mt::kMacShp1 + k]);
                      }, macroEdit(mt::kMacShp1 + k),
                      [this, k, hyper] {
                        if (hyper()) return k != 0;
                        const uint8_t v = inst().synOsc[k];
                        return v != static_cast<uint8_t>(mt::SynOsc::Square) && v != static_cast<uint8_t>(mt::SynOsc::Wt);
                      }, {}, [] { return "SHAPE: SQR / WT; HSAW: DENSITY ON OSC1"; }};
  }
  syn_[kSemi] = {"Semi2", [this](char* o, int n) { snprintf(o, n, "%+d", inst().synSemi); },
                 [this](int d) { inst().synSemi = static_cast<int8_t>(clampi(inst().synSemi + d, -24, 24)); }, hyper};
  syn_[kDetune] = {"Detune",
                   [this, hyper](char* o, int n) {
                     if (hyper()) snprintf(o, n, "+/-%.1f ct", mt::synHyperSpread(inst().macro[mt::kMacDet] / 127.f));
                     else snprintf(o, n, "%+d ct", (inst().macro[mt::kMacDet] - 64) * 50 / 64);
                   },
                   macroEdit(mt::kMacDet)};
  syn_[kSync] = {"Sync", [this](char* o, int n) { snprintf(o, n, "%s", inst().synSync ? "ON" : "OFF"); },
                 [this](int d) { inst().synSync = d > 0; }, hyper};
  syn_[kMix] = {"Mix", [this](char* o, int n) { snprintf(o, n, "%d%%", (inst().macro[mt::kMacMix] * 100 + 63) / 127); },
                macroEdit(mt::kMacMix), hyper};
  syn_[kPhaseMode] = {"Phase mode", [this](char* o, int n) {
                       static const char* const kNames[] = {"RETRIG", "FREE", "RANDOM"};
                       const uint8_t v = inst().synPhaseMode;
                       snprintf(o, n, "%s", kNames[v < static_cast<uint8_t>(mt::SynPhaseMode::Count) ? v : 0]);
                     }, [this](int d) {
                       inst().synPhaseMode = static_cast<uint8_t>(clampi(inst().synPhaseMode + d, 0,
                           static_cast<int>(mt::SynPhaseMode::Count) - 1));
                     }};
  for (int k = 0; k < 2; ++k)
    syn_[kPhase1 + k] = {k ? "Phase2" : "Phase1", [this, k](char* o, int n) {
                          snprintf(o, n, "%u deg", static_cast<unsigned>(inst().synPhase[k]) * 360 / 128);
                        }, [this, k](int d) {
                          inst().synPhase[k] = static_cast<uint8_t>(clampi(inst().synPhase[k] + d, 0, 127));
                        }, [this, k, hyper] { return (k && hyper()) || inst().synPhaseMode == static_cast<uint8_t>(mt::SynPhaseMode::Free); },
                        {}, [] { return "INITIAL PHASE ONLY IN FREE MODE"; }};
  auto view = [this](char* o, int n) { snprintf(o, n, "%s", wave_.live() ? "LIVE" : "HOLD"); };
#ifdef DTRK_BRICK
  syn_[kOscView] = {"View", view, nullptr, {}, {}, [] { return "PRESS A TO TOGGLE HOLD / LIVE"; }};
  syn_[kModView] = {"View", view, nullptr, {}, {}, [] { return "PRESS A TO TOGGLE HOLD / LIVE"; }};
#else
  syn_[kOscView] = {"View", view, nullptr, {}, {}, [] { return "CLICK TO TOGGLE HOLD / LIVE"; }};
  syn_[kModView] = {"View", view, nullptr, {}, {}, [] { return "CLICK TO TOGGLE HOLD / LIVE"; }};
#endif
  syn_[kSub] = {"Sub", [this](char* o, int n) { snprintf(o, n, "%u", inst().synSub); },
                [this](int d) { inst().synSub = static_cast<uint8_t>(clampi(inst().synSub + d, 0, 127)); }};
  syn_[kSubWave] = {"Sub wave", [this](char* o, int n) {
                     static const char* const kNames[] = {"SQR", "SIN", "TRI"};
                     const uint8_t v = inst().synSubWave;
                     snprintf(o, n, "%s", kNames[v < static_cast<uint8_t>(mt::SynSubWave::Count) ? v : 0]);
                   }, [this](int d) {
                     inst().synSubWave = static_cast<uint8_t>(clampi(inst().synSubWave + d, 0,
                         static_cast<int>(mt::SynSubWave::Count) - 1));
                   }, [this] { return inst().synSub == 0; }, {}, [] { return "SET SUB ABOVE ZERO"; }};
  syn_[kSubOct] = {"Sub oct", [this](char* o, int n) { snprintf(o, n, "%s", inst().synSubOct ? "-2" : "-1"); },
                   [this](int d) { inst().synSubOct = d > 0 ? 1 : 0; }, [this] { return inst().synSub == 0; }};
  syn_[kNoise] = {"Noise", [this](char* o, int n) { snprintf(o, n, "%u", inst().synNoise); },
                  [this](int d) { inst().synNoise = static_cast<uint8_t>(clampi(inst().synNoise + d, 0, 127)); }};
  syn_[kRing] = {"Ring",
                 [this](char* o, int n) {
                   if (inst().synRing) snprintf(o, n, "%u", inst().synRing);
                   else snprintf(o, n, "OFF");
                 },
                 [this](int d) { inst().synRing = static_cast<uint8_t>(clampi(inst().synRing + d, 0, 127)); }, hyper};
  syn_[kFold] = {"Fold",
                 [this](char* o, int n) {
                   if (inst().synFold) snprintf(o, n, "%u", inst().synFold);
                   else snprintf(o, n, "OFF");
                 },
                 [this](int d) { inst().synFold = static_cast<uint8_t>(clampi(inst().synFold + d, 0, 127)); }};
  syn_[kEnvTarget] = {"Env target", [this](char* o, int n) {
                       static const char* const kNames[] = {"SHAPE", "FOLD", "RING", "MIX", "PITCH2"};
                       const uint8_t v = inst().synEnvDest;
                       snprintf(o, n, "%s", kNames[v < static_cast<uint8_t>(mt::SynEnvDest::Count) ? v : 0]);
                     }, [this, hyper](int d) {
                       inst().synEnvDest = static_cast<uint8_t>(clampi(inst().synEnvDest + d, 0,
                           hyper() ? static_cast<int>(mt::SynEnvDest::Fold) : static_cast<int>(mt::SynEnvDest::Count) - 1));
                     }};
  syn_[kSenv] = {"Env amt", [this](char* o, int n) {
                  const int amount = inst().macro[mt::kMacSenv] - 64;
                  if (inst().synEnvDest == static_cast<uint8_t>(mt::SynEnvDest::Pitch2))
                    snprintf(o, n, "%+.1f st", static_cast<double>(amount * (24.f / 64.f)));
                  else snprintf(o, n, "%+d", amount);
                },
                 macroEdit(mt::kMacSenv)};
  auto noSenv = [this] { return inst().macro[mt::kMacSenv] == 64; };
  syn_[kEAtk] = {"Env atk", [this](char* o, int n) { envMilliseconds(mt::synModAttackMs(inst().synEAtk), o, n); },
                 [this](int d) { inst().synEAtk = static_cast<uint8_t>(clampi(inst().synEAtk + d, 0, 127)); }, noSenv};
  syn_[kEDec] = {"Env dec",
                 [this](char* o, int n) {
                   if (inst().synEDec) envMilliseconds(mt::synDecaySpanMs(inst().synEDec), o, n);
                   else snprintf(o, n, "HOLD");
                 },
                 [this](int d) { inst().synEDec = static_cast<uint8_t>(clampi(inst().synEDec + d, 0, 127)); }, noSenv};
  auto analog = [this] { return mt::synAnalog(inst().fltMode); };
  syn_[kSatType] = {"Sat type", [this](char* o, int n) {
                     static const char* const names[] = {"OFF", "LIGHT", "SOFT", "MIDDLE", "HARD", "DIGITAL", "SHAPER", "RECT"};
                     static_assert(sizeof(names) / sizeof(names[0]) == static_cast<int>(mt::SynSatType::Count), "sat names");
                     snprintf(o, n, "%s", names[inst().synSatType < static_cast<uint8_t>(mt::SynSatType::Count) ? inst().synSatType : 0]);
                   }, [this](int d) {
                     const int old = inst().synSatType;
                     inst().synSatType = static_cast<uint8_t>(clampi(old + d, 0, static_cast<int>(mt::SynSatType::Count) - 1));
                     if (!old && inst().synSatType && !inst().fmSat) inst().fmSat = 64;
                   }, analog, {}, [] { return "ANALOG USES ITS OWN SATURATION"; }};
  syn_[kSatLevel] = {"Sat input", [this](char* o, int n) { snprintf(o, n, "%+d", inst().fmSat - 64); },
                    [this](int d) { inst().fmSat = static_cast<uint8_t>(clampi(inst().fmSat + d, 0, 127)); },
                    [this, analog] { return !analog() && !inst().synSatType; }, {}, [] { return "INPUT LEVEL INTO SATURATION / ANALOG"; }};
  // STRING: DAMP (as the T60 0.05 s x 200^(v/127)), BRIGHT, STRUCT, POS, EXC (0 = click, else a burst).
  string_[kStrModel] = {"Model", [this](char* o, int n) { snprintf(o, n, "%s", mt::stringModelName(inst().machine)); },
                        [this](int d) {
                          inst().machine = static_cast<uint8_t>(
                              clampi(inst().machine + d, 0, static_cast<int>(mt::StringModel::Count) - 1));
                        }};
  string_[kStrDamp] = {"Damp",
                       [this](char* o, int n) {
                         const float t60 = 0.05f * powf(200.0f, inst().macro[mt::kMacDamp] / 127.0f);
                         if (t60 < 1.0f) snprintf(o, n, "%.2f s", static_cast<double>(t60));
                         else snprintf(o, n, "%.1f s", static_cast<double>(t60));
                       },
                       macroEdit(mt::kMacDamp)};
  string_[kStrBright] = {"Bright", macroNum(mt::kMacBright), macroEdit(mt::kMacBright)};
  string_[kStrStruct] = {"Struct", macroNum(mt::kMacStruct), macroEdit(mt::kMacStruct)};
  string_[kStrPos] = {"Position",
                      [this](char* o, int n) { snprintf(o, n, "%d%%", (inst().macro[mt::kMacPos] * 100 + 63) / 127); },
                      macroEdit(mt::kMacPos)};
  string_[kStrExc] = {"Excite",
                      [this](char* o, int n) {
                        const float e = inst().macro[mt::kMacExc] / 127.0f;
                        if (inst().macro[mt::kMacExc] == 0) snprintf(o, n, "CLICK");
                        else snprintf(o, n, "%.1f ms", static_cast<double>(0.5f + 20.0f * e * e));
                      },
                      macroEdit(mt::kMacExc)};
#ifdef DTRK_BRICK
  for (auto* rows : {chip_, sample_, fm_, drum_, syn_, string_, lofi_})
    for (int row : {kType, kMode}) rows[row].brickCoarse = false;
  chip_[kWave].brickCoarse = chip_[kChipStep].brickCoarse = false;
  fm_[kMachine].brickCoarse = drum_[kMachine].brickCoarse = drum_[kDrumModel].brickCoarse = false;
  lofi_[kMachine].brickCoarse = lofi_[kFormula].brickCoarse = lofi_[kLofiSync].brickCoarse = false;
  for (int row : {kOsc1, kOsc2, kTable1, kTable2, kSync, kPhaseMode, kSubWave, kSubOct, kEnvTarget, kSatType})
    syn_[row].brickCoarse = false;
  string_[kStrModel].brickCoarse = false;
#endif
  initTail(chip_ + kChipRows);
  initTail(sample_ + kCommon);
  initTail(fm_ + kFmRows);
  initTail(drum_ + kDrumRows);
  initTail(syn_ + kSynRows);
  initTail(string_ + kStringRows);
  initTail(lofi_ + kLofiRows);
  initKit();
  initMatrix();
  list_.setParams(chip_, kMainRows);  // MAIN of shown_ (Chip)
  list_.setVisibleRows(kListRows);
  list_.setPageBar(true);
  list_.setOnEdit([this] {
    app_.markDirty();
    syncParams();
  });
  // Shift+click while editing puts the whole instrument back (a type change resets other fields).
  list_.setEditScope([this]() -> void* { return &inst(); }, sizeof(mt::Instrument));
  list_.setOnCancel([this] { app_.toast("CANCEL"); });
  presets_.setOnClose([this] { afterPresets(); });
  wt_.setOnClose([this] { app_.invalidate(); });
  samplePicker_.setOnClose([this] {
    editor_.bind(instr_);
    syncParams();
    app_.invalidate();
  });
}

void InstScreen::initMatrix() {
  auto route = [this]() -> mt::ModRoute& { return inst().mod[modSel_]; };
  auto off = [route] { return route().source == 0; };
  matrix_[0] = {"Route", [this](char* o, int n) { snprintf(o,n,"%d / %d",modSel_+1,mt::kModRoutes); },
    [this](int d) { modSel_=clampi(modSel_+d,0,mt::kModRoutes-1); matrix_[3].label=matrixDepthNames[modSel_]; }};
  matrix_[1] = {"Source", [route](char* o,int n) { snprintf(o,n,"%s",mt::modSourceName(route().source)); },
    [route](int d) { route().source=clampi(route().source+d,0,int(mt::ModSource::Count)-1); }};
  matrix_[2] = {"Target", [this,route](char* o,int n) { snprintf(o,n,"%s",mt::lfoDestName(route().dest,inst().type)); },
    [this,route](int d) { route().dest=mt::modDestStep(route().dest,d,inst().type); },off,
    [this,route] { return !mt::lfoDestValid(route().dest,inst().type); }};
  matrix_[3] = {matrixDepthNames[0], [route](char* o,int n) { snprintf(o,n,"%+d",route().amount); },
    [route](int d) { route().amount=clampi(route().amount+d,-64,63); },off};
  matrix_[4] = {"Polarity", [route](char* o,int n) {
      const char* const names[]={"NATIVE","0..1","-1..1"};
      snprintf(o,n,"%s",names[route().polarity<3?route().polarity:0]); },
    [route](int d) { route().polarity=clampi(route().polarity+d,0,2); },off};
  matrix_[5] = {"Depth via", [route](char* o,int n) { snprintf(o,n,"%s",mt::modSourceName(route().via)); },
    [route](int d) { route().via=clampi(route().via+d,0,int(mt::ModSource::Count)-1); },off};
  for (int i=2;i<6;++i) matrix_[i].hint=[] { return "Select a matrix Source"; };
#ifdef DTRK_BRICK
  for (int row : {0, 1, 2, 4, 5}) matrix_[row].brickCoarse = false;
#endif
}

void InstScreen::initKit() {
  kit_[0] = chip_[kName];
  kit_[1] = chip_[kType];
  kit_[2] = chip_[kSend];
  kit_[3] = chip_[kRsend];
  static const char* const kSrcLabels[] = {"L1 Src",  "L2 Src",  "L3 Src",  "L4 Src",  "L5 Src",  "L6 Src",
                                           "L7 Src",  "L8 Src",  "L9 Src",  "L10 Src", "L11 Src", "L12 Src",
                                           "L13 Src", "L14 Src", "L15 Src", "L16 Src"};
  static_assert(sizeof(kSrcLabels) / sizeof(kSrcLabels[0]) == mt::kKitLanes, "a label per lane");
  for (int l = 0; l < mt::kKitLanes; ++l) {
    Param* r = kit_ + kKitMain + l * kLaneRows;
    auto lane = [this, l]() -> mt::KitLane& { return inst().kit[l]; };
    // Src: SAMPLE (its own sampler) / INST (one of the instruments). SAMPLE drops the instrument.
    r[kLaneSrc] = {kSrcLabels[l],
                   [lane](char* o, int n) { snprintf(o, n, "%s", lane().instr < mt::kInstruments ? "INST" : "SAMPLE"); },
                   [lane](int d) {
                     mt::KitLane& ln = lane();
                     if (d > 0) {
                       if (ln.instr >= mt::kInstruments) ln.instr = 0;
                     } else {
                       ln.instr = mt::kNoInstr;
                     }
                   }};
    // Sample: project list order, "---" (none) before the first; red when missing from the bank.
    r[kLaneSample] = {"  Sample",
                      [lane](char* o, int n) { snprintf(o, n, "%s", lane().sample[0] ? lane().sample : "---"); },
                      [this, lane](int d) {
                        const mt::Project& p = app_.project();
                        mt::KitLane& ln = lane();
                        const int cur = mt::projSampleFind(p, ln.sample);
                        const int i = clampi(cur + d, -1, p.sampleCount - 1);
                        if (i == cur) return;
                        if (i < 0) ln.sample[0] = 0;
                        else snprintf(ln.sample, sizeof(ln.sample), "%s", p.samples[i].name);
                      },
                      {},
                      [this, lane] {
                        const mt::KitLane& ln = lane();
                        if (!ln.sample[0]) return false;
                        const audio::BankView& v = audio::bankView();
                        return v.mounted && !v.sampleCached(mt::projSampleFind(app_.project(), ln.sample));
                      }};
    // Instr: INS1..16; a SAMPLE instrument moves the lane note to its root (the sample keeps its pitch).
    r[kLaneInstr] = {"  Instr",
                     [this, lane](char* o, int n) {
                       const uint8_t i = lane().instr < mt::kInstruments ? lane().instr : 0;
                       snprintf(o, n, "INS%u %s", i + 1u, app_.project().instruments[i].name);
                     },
                     [this, l, lane](int d) {
                       mt::KitLane& ln = lane();
                       ln.instr = static_cast<uint8_t>(clampi(ln.instr + d, 0, mt::kInstruments - 1));
                       const mt::Instrument& m = app_.project().instruments[ln.instr];
                       if (m.type == mt::InstrType::Sample) ln.note = mt::kitFreeNote(inst(), l, m.root);
                     },
                     {},
                     [this, lane] {
                       const uint8_t i = lane().instr;
                       return i < mt::kInstruments && app_.project().instruments[i].type == mt::InstrType::Kit;
                     }};
    r[kLaneVol] = {"  Volume", [lane](char* o, int n) { snprintf(o, n, "%u", lane().vol); },
                   [lane](int d) { lane().vol = static_cast<uint8_t>(clampi(lane().vol + d, 0, 127)); }};
    r[kLanePitch] = {"  Pitch", [lane](char* o, int n) { snprintf(o, n, "%+d", lane().pitch); },
                     [lane](int d) { lane().pitch = static_cast<int8_t>(clampi(lane().pitch + d, -24, 24)); }};
    r[kLaneDecay] = {"  Decay",
                     [lane](char* o, int n) {
                       if (lane().decay) envTime(lane().decay, o, n);
                       else snprintf(o, n, "FULL");
                     },
                     [lane](int d) { lane().decay = mt::stepTimeParam(lane().decay, d, mt::envTimeMs); }};
    // Note: sent on MIDI tracks and the pitch a sampler lane plays its sample at; skips other lanes' notes.
    r[kLaneNote] = {"  Note",
                    [lane](char* o, int n) {
                      char nn[4];
                      mt::noteName(lane().note, nn);
                      snprintf(o, n, "%s", nn);
                    },
                    [this, l, lane](int d) {
                      const int dir = d > 0 ? 1 : -1;
                      lane().note = mt::kitFreeNote(inst(), l, lane().note + d, dir);
                    }};
  }
#ifdef DTRK_BRICK
  kit_[kType].brickCoarse = false;
  for (int lane = 0; lane < mt::kKitLanes; ++lane) {
    auto* rows = kit_ + kKitMain + lane * kLaneRows;
    for (int row : {kLaneSrc, kLaneSample, kLaneInstr, kLaneNote}) rows[row].brickCoarse = false;
  }
#endif
}

void InstScreen::buildLanes(int first, bool keep) {
  int n = 0;
  for (int l = first; l < first + kLanesPerPage && l < mt::kKitLanes; ++l) {
    const Param* r = kit_ + kKitMain + l * kLaneRows;
    const bool instMode = inst().kit[l].instr < mt::kInstruments;
    for (int k = 0; k < kLaneRows; ++k) {
      const bool sampleOnly = k == kLaneSample || k == kLaneVol || k == kLanePitch || k == kLaneDecay;
      if ((instMode && sampleOnly) || (!instMode && k == kLaneInstr)) continue;
      kitShown_[n++] = r[k];
    }
  }
  if (keep) list_.replaceParams(kitShown_, n);
  else list_.setParams(kitShown_, n);
}

void InstScreen::initTail(Param* t) {
  auto off = [this] { return inst().fltMode == static_cast<uint8_t>(mt::FltMode::Off); };
  auto noEnv = [this, off] { return off() || inst().fenv == 0; };
  t[kFltMode] = {"Filter",
                 [this](char* o, int n) {
                   static const char* const kNames[] = {"OFF", "LP", "BP", "HP", "LADDER", "MS20", "COMB", "FORMANT", "SID", "ANALOG1", "ANALOG2", "ANALOG3", "ANALOG4"};
                   static_assert(sizeof(kNames) / sizeof(kNames[0]) == static_cast<int>(mt::FltMode::Count), "names");
                   snprintf(o, n, "%s", kNames[inst().fltMode % static_cast<int>(mt::FltMode::Count)]);
                 },
                 [this](int d) {
                   constexpr int kMax = static_cast<int>(mt::FltMode::Count) - 1;
                   int v = clampi(inst().fltMode + d, 0, kMax);
                   // STRING takes the voice's delay line: no COMB, step over it in both directions.
                   if (inst().type == mt::InstrType::String && v == static_cast<int>(mt::FltMode::Comb) && d)
                     v = clampi(v + (d > 0 ? 1 : -1), 0, kMax);
                   if (inst().type == mt::InstrType::Synth && mt::synAnalog(static_cast<uint8_t>(v)) &&
                       !mt::synAnalog(inst().fltMode) && !inst().fmSat) inst().fmSat = 64;
                   inst().fltMode = static_cast<uint8_t>(v);
                 }};
  t[kCutoff] = {"Cutoff",
                [this](char* o, int n) {
                  if (inst().fltMode == static_cast<uint8_t>(mt::FltMode::Formant)) {
                    // FORMANT: the vowel the knob sets (A E I O U evenly over 0..127), "A>E" between.
                    static const char kV[] = "AEIOU";
                    const int q = (inst().cutoff * 8 + 63) / 127;  // 0..8, odd = between two vowels
                    if (q & 1) snprintf(o, n, "%c>%c", kV[q / 2], kV[q / 2 + 1]);
                    else snprintf(o, n, "%c", kV[q / 2]);
                    return;
                  }
                  const bool synLp = inst().type == mt::InstrType::Synth && inst().fltMode == static_cast<uint8_t>(mt::FltMode::Lp);
                  const float hz = synLp ? fminf(mt::kSynthRate * .45f, 20.f * exp2f(mt::synLpOctaves(inst().cutoff))) : mt::cutoffHz(inst().cutoff);
                  if (hz < 1000) snprintf(o, n, "%u Hz", static_cast<unsigned>(hz + 0.5f));
                  else snprintf(o, n, "%.1f kHz", hz / 1000.f);
                },
                [this](int d) { inst().cutoff = static_cast<uint8_t>(clampi(inst().cutoff + d, 0, 127)); }, off};
  t[kReso] = {"Reso", [this](char* o, int n) { snprintf(o, n, "%u", inst().reso); },
              [this](int d) { inst().reso = static_cast<uint8_t>(clampi(inst().reso + d, 0, 127)); }, off};
  t[kFEnv] = {"Flt env", [this](char* o, int n) { snprintf(o, n, "%+d", inst().fenv); },
              [this](int d) { inst().fenv = static_cast<int8_t>(clampi(inst().fenv + d, -64, 63)); }, off};
  t[kFAtk] = {"Flt attack", [this](char* o, int n) { envMilliseconds(inst().type == mt::InstrType::Synth ? mt::synModAttackMs(inst().fAtk) : mt::envTimeMs(inst().fAtk), o, n); },
              [this](int d) {
                inst().fAtk = mt::stepTimeParam(inst().fAtk, d, [this](uint8_t v) {
                  return inst().type == mt::InstrType::Synth ? mt::synModAttackMs(v) : mt::envTimeMs(v);
                });
              }, noEnv};
  t[kFDec] = {"Flt decay",
              [this](char* o, int n) {
                if (inst().fDec) envMilliseconds(inst().type == mt::InstrType::Synth ? mt::synDecaySpanMs(inst().fDec) : mt::envTimeMs(inst().fDec), o, n);
                else snprintf(o, n, "HOLD");
              },
              [this](int d) {
                inst().fDec = mt::stepTimeParam(inst().fDec, d, [this](uint8_t v) {
                  return inst().type == mt::InstrType::Synth ? mt::synDecaySpanMs(v) : mt::envTimeMs(v);
                });
              }, noEnv};
  t[kKeytrack] = {"Key track",
                  [this](char* o, int n) { snprintf(o, n, "%d%%", (inst().keytrack * 100 + 63) / 127); },
                  [this](int d) { inst().keytrack = static_cast<uint8_t>(clampi(inst().keytrack + d, 0, 127)); },
                  [this, off] { return off() || inst().fltMode == static_cast<uint8_t>(mt::FltMode::Formant); }};
  // LFO page: the selected LFO (1..4) of the instrument; the others keep running. Rows read a copy
  // (lfoAt) and write through lfoRef: GCC 14 (xtensa) miscompiled a read through the reference
  // struct in the Dest row into a load from address 0 (PANIC on any non-SYNTH instrument).
  auto cfg = [this] { return mt::lfoAt(inst(), lfoSel_); };
  auto lfo = [this] { return mt::lfoRef(inst(), lfoSel_); };
  auto noLfo = [this,cfg] { return cfg().depth == 0 && !(mt::modLfoMask(inst()) & (1u << lfoSel_)); };
  t[kLfoSel] = {"LFO",
                [this](char* o, int n) {
                  int on = 0;
                  for (int i = 0; i < mt::kLfos; ++i) on += mt::lfoAt(inst(), i).depth != 0;
                  snprintf(o, n, "%d  (%d ON)", lfoSel_ + 1, on);
                },
                [this](int d) { lfoSel_ = clampi(lfoSel_ + d, 0, mt::kLfos - 1); }};
  t[kLfoWave] = {"Wave",
                 [cfg](char* o, int n) {
                   static const char* const kNames[] = {"SINE", "TRI", "SAW", "SQR", "RND", "BYTE"};
                   static_assert(sizeof(kNames) / sizeof(kNames[0]) == static_cast<int>(mt::LfoWave::Count), "Wave");
                   snprintf(o, n, "%s", kNames[cfg().wave % static_cast<int>(mt::LfoWave::Count)]);
                 },
                 [cfg, lfo](int d) {
                   const uint8_t w = static_cast<uint8_t>(clampi(cfg().wave + d, 0, static_cast<int>(mt::LfoWave::Count) - 1));
                   lfo().wave = w;
                 },
                 noLfo};
  t[kLfoSync] = {"Sync", [cfg](char* o, int n) { snprintf(o, n, "%s", mt::lfoTempo(cfg().sync) ? "TEMPO" : "FREE"); },
                 [cfg, lfo](int d) {
                   const bool on = d > 0;
                   const uint8_t s = cfg().sync;
                   if (on == mt::lfoTempo(s)) return;
                   const mt::LfoRef l = lfo();
                   l.sync = static_cast<uint8_t>(on ? s | mt::kLfoTempo : s & ~mt::kLfoTempo);  // keeps Retrig
                   l.rate = on ? 6 : 64;  // 1/4, or about 1.6 Hz
                 },
                 noLfo};
  // Retrig OFF: one phase per instrument for all its voices (FREE runs on, TEMPO from the transport start).
  t[kLfoRetrig] = {"Retrig", [cfg](char* o, int n) { snprintf(o, n, "%s", mt::lfoFree(cfg().sync) ? "OFF" : "ON"); },
                   [cfg, lfo](int d) {
                     const uint8_t s = cfg().sync;
                     const uint8_t v = static_cast<uint8_t>(d > 0 ? s & ~mt::kLfoFree : s | mt::kLfoFree);
                     lfo().sync = v;
                   },
                   noLfo};
  t[kLfoRate] = {"Rate",
                 [cfg](char* o, int n) {
                   const mt::LfoCfg l = cfg();
                   if (mt::lfoTempo(l.sync)) snprintf(o, n, "%s", mt::lfoSyncName(l.rate));
                   else snprintf(o, n, "%.2f Hz", mt::lfoHz(l.rate));
                 },
                 [cfg, lfo](int d) {
                   const mt::LfoCfg l = cfg();
                   const uint8_t r = static_cast<uint8_t>(clampi(l.rate + d, 0, mt::lfoTempo(l.sync) ? mt::kLfoSyncSteps - 1 : 127));
                   lfo().rate = r;
                 },
                 noLfo};
  t[kLfoDepth] = {"Depth", [cfg](char* o, int n) { snprintf(o, n, "%+d", cfg().depth); },
                  [cfg, lfo](int d) {
                    const int8_t v = static_cast<int8_t>(clampi(cfg().depth + d, -64, 63));
                    lfo().depth = v;
                  }};
  // DRUM shows the generic macro names here, not the machine's; SYNTH its own.
  t[kLfoDest] = {"Dest",
                 [this, cfg](char* o, int n) { snprintf(o, n, "%s", mt::lfoDestName(cfg().dest, inst().type)); },
                 [this, cfg, lfo](int d) {
                   const uint8_t v = mt::lfoDestStep(cfg().dest, d, inst().type, lfoSel_);
                   lfo().dest = v;
                 },
                 noLfo};
  // Wave BYTE (Instrument::lfoByte of the selected LFO): the formula and its A; B / C are the formula's.
  // A formula change loads its A.
  auto notByte = [cfg, noLfo] { return noLfo() || cfg().wave != static_cast<uint8_t>(mt::LfoWave::Byte); };
  t[kLfoFormula] = {"Formula",
                    [this](char* o, int n) { snprintf(o, n, "%s", mt::byteFormula(inst().lfoByte[lfoSel_][0]).name); },
                    [this](int d) {
                      uint8_t* b = inst().lfoByte[lfoSel_];
                      const int c = mt::byteFormulaCount();
                      b[0] = static_cast<uint8_t>(((b[0] + d) % c + c) % c);
                      b[1] = mt::byteFormula(b[0]).a;
                    },
                    notByte};
  t[kLfoA] = {"A", [this](char* o, int n) { snprintf(o, n, "%u", inst().lfoByte[lfoSel_][1]); },
              [this](int d) {
                uint8_t* b = inst().lfoByte[lfoSel_];
                b[1] = static_cast<uint8_t>(clampi(b[1] + d, 0, 127));
              },
              [this, notByte] { return notByte() || !(mt::byteUses(mt::byteCode(inst().lfoByte[lfoSel_][0])) & 1); }};
#ifdef DTRK_BRICK
  for (int row : {kFltMode, kLfoSel, kLfoWave, kLfoSync, kLfoRetrig, kLfoDest, kLfoFormula})
    t[row].brickCoarse = false;
#endif
  for (int r : {kCutoff, kReso, kFEnv}) t[r].hint = [] { return "Enable Filter"; };
  for (int r : {kFAtk, kFDec})
    t[r].hint = [off] { return off() ? "Enable Filter" : "Set Flt env above/below zero"; };
  t[kKeytrack].hint = [off] { return off() ? "Enable Filter" : "FORMANT has no key tracking"; };
  for (int r : {kLfoWave, kLfoSync, kLfoRetrig, kLfoRate, kLfoDest})
    t[r].hint = [] { return "Set LFO Depth above/below zero"; };
  t[kLfoFormula].hint = [noLfo] { return noLfo() ? "Set LFO Depth above/below zero" : "Select LFO Wave BYTE"; };
  t[kLfoA].hint = [noLfo, notByte] {
    return noLfo() ? "Set LFO Depth above/below zero" : notByte() ? "Select LFO Wave BYTE" : "Formula does not use A";
  };

}

void InstScreen::relabel() {
  if (shown_ == mt::InstrType::Fm) {
    for (int k = 0; k < mt::kFmParams; ++k) {
      const char* name = mt::fmParamName(inst().machine, k);
      fm_[kMac0 + k].label = *name ? name : "-";
    }
    return;
  }
  if (shown_ == mt::InstrType::Lofi) {
    for (int k = 0; k < mt::kFmMacros; ++k) {
      const char* l = mt::lofiMacroName(inst().machine, k);
      lofi_[kLofiMac0 + k].label = *l ? l : "-";
    }
    return;
  }
  if (shown_ != mt::InstrType::Drum) return;
  for (int k = 0; k < mt::kFmMacros; ++k) {
    const char* l = mt::drumMacroName(inst().machine, k);
    drum_[kDrumMac0 + k].label = *l ? l : "-";
  }
}

mt::Instrument& InstScreen::inst() { return app_.project().instruments[instr_]; }

// Each encoder step applies the type, and a type change resets its own fields (KIT lanes, macros,
// machine). Leaving a type keeps a copy: turning back to it restores them instead of the defaults.
void InstScreen::setType(mt::InstrType v) {
  mt::Instrument& m = inst();
  if (v == m.type) return;
  wave_.reset();
  if (typeSnapInstr_ != instr_ || m.type == typeSnap_.type) {
    typeSnap_ = m;
    typeSnapInstr_ = instr_;
  }
  if (v != typeSnap_.type) {
    mt::instrSetType(m, v);
    return;
  }
  m.type = v;
  m.machine = typeSnap_.machine;
  memcpy(m.macro, typeSnap_.macro, sizeof(m.macro));
  memcpy(m.fmParam, typeSnap_.fmParam, sizeof(m.fmParam));
  memcpy(m.kit, typeSnap_.kit, sizeof(m.kit));
  m.lofiFormula = typeSnap_.lofiFormula;
  m.lofiSync = typeSnap_.lofiSync;
  m.lfoDest = typeSnap_.lfoDest;
  for (int i = 0; i < mt::kLfos - 1; ++i) m.lfo[i].dest = typeSnap_.lfo[i].dest;
}
const mt::Instrument& InstScreen::inst() const { return app_.project().instruments[instr_]; }

Param* InstScreen::rowsOf(mt::InstrType t) {
  switch (t) {
    case mt::InstrType::Sample: return sample_;
    case mt::InstrType::Fm: return fm_;
    case mt::InstrType::Drum: return drum_;
    case mt::InstrType::Synth:
      syn_[kShape1].label = inst().synOsc[0] == static_cast<uint8_t>(mt::SynOsc::HyperSaw) ? "Density" : "Shape1";
      return syn_;
    case mt::InstrType::String: return string_;
    case mt::InstrType::Lofi: return lofi_;
    default: return chip_;
  }
}

int InstScreen::countOf(mt::InstrType t) {
  switch (t) {
    case mt::InstrType::Sample: return 0;  // SampleEditor
    case mt::InstrType::Fm: return kFmRows - kCommon;
    case mt::InstrType::Drum: return kDrumRows - kCommon;
    case mt::InstrType::Synth: return kSynRows - kCommon;
    case mt::InstrType::String: return kStringRows - kCommon;
    case mt::InstrType::Lofi: return kLofiRows - kCommon;
    default: return kChipRows - kCommon;
  }
}

Param* InstScreen::rowsFor(mt::InstrType t, int page, int& count) {
  count = 0;
  if (t == mt::InstrType::Kit) {
    if (page != kPgMain) return nullptr;  // LANES: built from the lane modes
    count = kKitMain;
    return kit_;
  }
  if (t == mt::InstrType::Sample && page == kPgType) return nullptr;  // SampleEditor
  const bool syn = t == mt::InstrType::Synth;
  const int tail = kCommon + countOf(t);
  int off = 0, c = kMainRows;
  switch (page) {
    case kPgMain: break;
    case kPgEnv: off = kMainRows, c = kCommon - kMainRows; break;
    case kPgType: off = kCommon, c = syn ? kSynOscRows : countOf(t); break;
    case kPgType2:  // SYNTH only
      if (!syn) return nullptr;
      off = kSub, c = kSynRows - kSub;
      break;
    case kPgFilt: off = tail, c = kFiltRows; break;
    case kPgMatrix: count=6; matrix_[3].label=matrixDepthNames[modSel_]; return matrix_;
    case kPgLfo: off = tail + kFiltRows, c = kTailRows - kFiltRows; break;
    default: return nullptr;
  }
  count = c;
  return rowsOf(t) + off;
}

void InstScreen::syncParams() {
  const mt::InstrType t = inst().type;
  if (t == shown_) {
    // KIT lanes: a Src change or another KIT shows other rows.
    if (kit() && page_ != kPgMain) buildLanes(firstLane(), true);
    return;
  }
  shown_ = t;
  // Same page in the new type's rows; outside the type page the row and edit state stay (Type edit).
  const int sel = list_.sel();
  const bool ed = list_.editing();
  const bool hold = list_.holding();  // A + turn on Type: releasing A must still end the edit
  const bool bar = onEditor() ? editor_.barSelected() : list_.barSelected();
  showPage(physPage(), bar);
  if (page_ != kPgType && page_ != kPgType2 && !bar) {
    list_.setSel(sel);
    list_.setEdit(ed, hold);
  }
}

int InstScreen::physPage() const {
  if (kit()) return page_ == kPgMain ? 0 : (page_ == kPgType2 ? 2 : 1);
  if (synth() || page_ < kPgType2) return page_;
  return page_ == kPgType2 ? kPgType : page_ - 1;  // no MOD page: its rows are the type page's
}

int InstScreen::logicalPage(int phys) const {
  if (kit()) return phys == 0 ? kPgMain : (phys == 1 ? kPgType : kPgType2);
  return synth() || phys < kPgType2 ? phys : phys + 1;
}

int InstScreen::tableOsc() const {
  if (!synth() || page_ != kPgType || list_.editing()) return -1;
  const int r = kCommon + list_.sel();
  return r == kTable1 ? 0 : (r == kTable2 ? 1 : -1);
}

int InstScreen::kitSampleLane(int row) const {
  if (!kit() || (page_ != kPgType && page_ != kPgType2) || row < 0) return -1;
  int n = 0;
  const int first = firstLane();
  for (int l = first; l < first + kLanesPerPage && l < mt::kKitLanes; ++l) {
    const bool instMode = inst().kit[l].instr < mt::kInstruments;
    for (int k = 0; k < kLaneRows; ++k) {
      const bool sampleOnly = k == kLaneSample || k == kLaneVol || k == kLanePitch || k == kLaneDecay;
      if ((instMode && sampleOnly) || (!instMode && k == kLaneInstr)) continue;
      if (n == row) return k == kLaneSample ? l : -1;
      ++n;
    }
  }
  return -1;
}

bool InstScreen::viewRow(int row) const {
  if (!synth() || row < 0) return false;
  return (page_ == kPgType && row == kOscView - kCommon) ||
         (page_ == kPgType2 && row == kModView - kSub);
}

void InstScreen::showPage(int phys, bool bar) {
  const int n = pageCount();
  page_ = logicalPage((phys % n + n) % n);
  if (!synth() || (page_ != kPgType && page_ != kPgType2)) wave_.reset();
  leaveEdit();
  if (onEditor()) {
    editor_.enter(bar);
    return;
  }
  if (kit()) {
    if (page_ == kPgMain) list_.setParams(kit_, kKitMain);
    else buildLanes(firstLane(), false);
    list_.setVisibleRows(kListRows);
    if (bar) list_.selectBar();
    else list_.setSel(0);
    return;
  }
  int count = 0;
  Param* const rows = rowsFor(shown_, page_, count);
  list_.setParams(rows, count);
  list_.setVisibleRows(kListRows);
  if (bar) list_.selectBar();
  else list_.setSel(0);
}

void InstScreen::fixNames() {
  mt::Project& p = app_.project();
  for (int i = 0; i < mt::kInstruments; ++i) {
    if (p.instruments[i].name[0]) continue;
    engine::lockProject();
    snprintf(p.instruments[i].name, sizeof(p.instruments[i].name), "INS%d", i + 1);
    engine::unlockProject();
  }
}

void InstScreen::leaveEdit() {
  list_.setEdit(false);
  editor_.leaveEdit();
  namePos_ = 0;
  fixNames();
}

bool InstScreen::recShown() const { return app_.rec().shownIn(RecDialog::Mode::Sample); }

void InstScreen::onEnter() {
  wave_.reset();
  leaveEdit();
  typeSnapInstr_ = -1;
  instr_ = app_.project().tracks[app_.curTrack()].instr % mt::kInstruments;
  editor_.bind(instr_);
  syncParams();
}

void InstScreen::onLeave() {
  wave_.reset();
  if (recShown()) {
    app_.rec().stop();  // a running take is saved and bound
    app_.rec().hide();  // the window stays after a STOP: closed here
  }
  if (presets_.isOpen()) presets_.close(false);
  if (wt_.isOpen()) wt_.close();
  if (samplePicker_.isOpen()) samplePicker_.close();
  wtMake_.cancel();
  extract_.cancel();
  bounce_.cancel();
}

void InstScreen::onProjectReplaced() {
  wave_.reset();
  mut_.slot = -1;  // belongs to the old project
  typeSnapInstr_ = -1;
  // The instrument the browsers would restore / set belongs to the old project.
  if (presets_.isOpen()) presets_.close(true);
  if (wt_.isOpen()) wt_.close();
  if (samplePicker_.isOpen()) samplePicker_.close();
  wtMake_.cancel();
  extract_.cancel();
  bounce_.cancel();
  onEnter();
}

void InstScreen::afterPresets() {
  editor_.bind(instr_);
  syncParams();
  fixNames();
}

void InstScreen::openTables(int osc) {
  leaveEdit();
  // The picker covers the graph. Release its up-to-192 KB WT scratch before
  // allocating the browser's list; both share the ESP's limited PSRAM.
  wave_.reset();
  wt_.open(instr_, osc);
}

void InstScreen::openSamplePicker(int lane) {
  leaveEdit();
  wave_.reset();
  samplePicker_.open(instr_, lane);
}

void InstScreen::presetMenu() {
  leaveEdit();
  if (inst().type == mt::InstrType::Kit) {  // factory kits only: no Save
    enum : int { kKitLoad, kKitShot };
    const MenuItem items[] = {{"Load kit...", kKitLoad}, {"Save one-shot...", kKitShot}};
    char title[28];
    snprintf(title, sizeof(title), "KIT I%02d %s", instr_ + 1, inst().name);
    app_.menu().open(title, items, 2, [this](int id) {
      if (id == kKitLoad) {
        typeSnapInstr_ = -1;
        presets_.open(PresetBrowser::Mode::Load, instr_);
      } else if (id == kKitShot) {  // dry: the baked lanes play through the track's insert
        bounce_.openKit(instr_, [this] { syncParams(); });  // the baked lanes show SAMPLE rows
      }
    });
    return;
  }
  enum : int { kLoad, kSave, kChop, kAdd, kDel, kClear, kClearConfirm, kCancel, kToWt, kExtractRegion, kExtractSlice, kStretch, kRec, kShot,
               kLoadSample, kRecordGroup, kSlicesGroup, kConvertGroup, kPresetsGroup, kMutateGroup };
  auto choose = [this](int id) {
    switch (id) {
      case kLoadSample: openSamplePicker(-1); break;
      case kChop: editor_.chop(); break;
      case kRec: app_.rec().open(instr_, [this] { editor_.bind(instr_); }); break;
      case kShot: {
        const int t = app_.curTrack();
        const uint8_t ins = app_.project().tracks[t].instr == instr_ ? static_cast<uint8_t>(t) : mt::kTracks;
        const uint8_t note=onEditor()?editor_.previewNote():kPreviewNote;
        if (note>127) app_.toast("USE EXTRACT SLICE");
        else bounce_.open(instr_,note,ins);
        break;
      }
      case kStretch: {
        int index;uint32_t from,to,rate;
        if (editor_.extractSource(false,index,from,to,rate)) extract_.openStretch(instr_,index,from,to,rate);
        else app_.toast("NO SAMPLE REGION");
        break;
      }
      case kExtractRegion:
      case kExtractSlice: {
        int index;
        uint32_t from, to, rate;
        if (editor_.extractSource(id == kExtractSlice, index, from, to, rate))
          extract_.open(instr_, index, from, to, rate);
        else app_.toast("NO SAMPLE REGION");
        break;
      }
      case kToWt: {
        int idx;
        uint32_t from, to, rate;
        if (editor_.wtSource(idx, from, to, rate)) wtMake_.open(idx, from, to, rate, inst().sample);
        break;
      }
      case kAdd: editor_.addSlice(app_.shift()); break;
      case kDel: editor_.deleteSlice(); break;
      case kClear: {
        const MenuItem confirm[] = {{"Cancel", kCancel}, {"Clear slices", kClearConfirm}};
        app_.menu().openChild("CLEAR SLICES?", confirm, 2, [this](int i) {
          if (i == kClearConfirm) editor_.clearSlices();
        });
        break;
      }
      case kLoad:
      case kSave:
        typeSnapInstr_ = -1;
        presets_.open(id == kSave ? PresetBrowser::Mode::Save : PresetBrowser::Mode::Load, instr_);
        break;
      case kMutateGroup: openMutateMenu(); break;
      default: break;
    }
  };
  if (onEditor()) {
    editor_.bind(instr_);
    const MenuItem groups[] = {{"Load sample...", kLoadSample}, {"Record / render...", kRecordGroup},
                               {"Slices...", kSlicesGroup}, {"Convert...", kConvertGroup},
                               {"Presets...", kPresetsGroup}, {"Mutate...", kMutateGroup}};
    char title[28];
    snprintf(title, sizeof(title), "SAMPLE I%02d %s", instr_ + 1, inst().name);
    app_.menu().open(title, groups, 6, [this, choose](int group) {
      char title[28];
      if (group == kLoadSample) { openSamplePicker(-1); return; }
      if (group == kMutateGroup) { openMutateMenu(); return; }
      if (group == kRecordGroup) {
        const MenuItem rows[] = {{"Record sample...", kRec}, {"Save one-shot...", kShot}};
        snprintf(title, sizeof(title), "RECORD / RENDER I%02d", instr_ + 1);
        app_.menu().openChild(title, rows, 2, choose);
      } else if (group == kSlicesGroup) {
        const MenuItem rows[] = {{"Chop", kChop}, {"Add slice", kAdd},
                                {"Delete slice", kDel, editor_.sliceSelected()},
                                {"Clear slices...", kClear, editor_.hasSlices()}};
        snprintf(title, sizeof(title), "SLICES I%02d", instr_ + 1);
        app_.menu().openChild(title, rows, 4, choose);
      } else if (group == kConvertGroup) {
        int wi; uint32_t wf, wt, wr;
        MenuItem rows[4];
        int count = 0;
        rows[count++] = {"Time stretch / BPM...",kStretch,editor_.extractSource(false,wi,wf,wt,wr)};
        rows[count++] = {"Extract region...", kExtractRegion, editor_.extractSource(false, wi, wf, wt, wr)};
        if (editor_.sliceSelected())
          rows[count++] = {"Extract slice...", kExtractSlice, editor_.extractSource(true, wi, wf, wt, wr)};
        rows[count++] = {"To wavetable...", kToWt, editor_.wtSource(wi, wf, wt, wr)};
        snprintf(title, sizeof(title), "CONVERT I%02d", instr_ + 1);
        app_.menu().openChild(title, rows, count, choose);
      } else if (group == kPresetsGroup) {
        const MenuItem rows[] = {{"Load preset...", kLoad}, {"Save preset...", kSave}};
        snprintf(title, sizeof(title), "PRESETS I%02d", instr_ + 1);
        app_.menu().openChild(title, rows, 2, choose);
      }
    });
    return;
  }
  const MenuItem items[] = {{"Load preset...", kLoad}, {"Save preset...", kSave},
                            {"Save one-shot...", kShot}, {"Mutate...", kMutateGroup}};
  char title[28];
  snprintf(title, sizeof(title), "PRESET I%02d %s", instr_ + 1, inst().name);
  app_.menu().open(title, items, 4, choose);
}

void InstScreen::openMutateMenu(bool refresh) {
  char strength[28], title[28];
  snprintf(strength, sizeof(strength), "Strength: %d%%", mutateStrength_);
  snprintf(title, sizeof(title), "MUTATE I%02d", instr_ + 1);
  const bool canUndo = mut_.slot == instr_ && mt::mutateCanRestore(app_.project(), mut_);
  const MenuItem rows[] = {{strength, 0}, {"Apply mutation", 1}, {"Undo mutation", 2, canUndo}};
  auto choose = [this](int id) {
    if (id == 0) {
      const MenuItem choices[] = {{"15%", 15}, {"30%", 30}, {"60%", 60}};
      app_.menu().openChild("MUTATE STRENGTH", choices, 3, [this](int strength) {
        mutateStrength_ = strength;
        app_.menu().back();
        openMutateMenu(true);
      });
    } else if (id == 1) mutate(mutateStrength_);
    else if (id == 2) undoMutate();
  };
  if (refresh) app_.menu().replace(title, rows, 3, choose);
  else app_.menu().openChild(title, rows, 3, choose);
}

void InstScreen::mutate(int strength) {
  leaveEdit();
  engine::lockProject();
  const bool ok = mt::mutateSlot(app_.project(), instr_, strength, esp_random(), mut_);
  engine::unlockProject();
  if (!ok) {
    app_.toast("NOTHING TO MUTATE");
    return;
  }
  app_.markDirty();
  syncParams();
  char msg[24];
  snprintf(msg, sizeof(msg), "MUTATE %d%%", strength);
  app_.toast(msg);
  preview();
}

void InstScreen::undoMutate() {
  if (mut_.slot != instr_) return;
  leaveEdit();
  engine::lockProject();
  const bool ok = mt::mutateRestore(app_.project(), mut_);
  engine::unlockProject();
  if (!ok) return;
  app_.markDirty();
  syncParams();
  app_.toast("UNDO MUTATE");
  preview();
}

void InstScreen::onATap(bool shift) {
  if (recShown() || presets_.isOpen() || wt_.isOpen() || samplePicker_.isOpen() || wtMake_.isOpen() || extract_.isOpen() || bounce_.isOpen() || !onEditor()) return;
  editor_.bind(instr_);
  editor_.stepMarker(shift ? -1 : 1);
}

void InstScreen::changeInstr(int d) {
  wave_.reset();
  leaveEdit();
  instr_ = ((instr_ + d) % mt::kInstruments + mt::kInstruments) % mt::kInstruments;
  editor_.bind(instr_);
  syncParams();
}

bool InstScreen::buttonsBusy() const { return !recShown() && !presets_.isOpen() && !samplePicker_.isOpen() && !wtMake_.isOpen() && !extract_.isOpen() && !bounce_.isOpen() && onEditor(); }

bool InstScreen::knobRow(int& page, const char*& label) {
  if (recShown() || presets_.isOpen() || wt_.isOpen() || samplePicker_.isOpen() || wtMake_.isOpen() || extract_.isOpen() || bounce_.isOpen()) return false;
  if (!onTrackInstr() || onEditor() || (kit() && page_ != kPgMain) || page_ == kPgLfo) return false;
  if (page_ == kPgMatrix && list_.sel() != 3) return false;
  if (page_ == kPgMain && (list_.sel() == kName || list_.sel() == kType)) return false;  // KIT MAIN too
  relabel();  // the label as knobTurn's relabel() for this instrument gives it (DRUM / LOFI macros)
  const Param* r = list_.knobRow(mt::kKnobLabel - 1);
  if (!r) return false;
  page = page_;
  label = r->label;
  return true;
}

bool InstScreen::knobBusy(int track) {
  if (track < 0 || track >= mt::kTracks) return false;
  if (app_.project().tracks[track].instr % mt::kInstruments != instr_) return false;
  return list_.editing() || editor_.editing() || recShown() || presets_.isOpen() || wt_.isOpen() ||
         samplePicker_.isOpen() || wtMake_.isOpen() || extract_.isOpen() || bounce_.isOpen();
}

bool InstScreen::onTrackInstr() const {
  return instr_ == app_.project().tracks[app_.curTrack()].instr % mt::kInstruments;
}

// The track's instrument, shown for the call only: inst() and the rows' closures read instr_ / shown_.
bool InstScreen::knobTurn(int track, int page, const char* label, int delta, char* val, int n) {
  if (track < 0 || track >= mt::kTracks) return false;
  const int target = app_.project().tracks[track].instr % mt::kInstruments;
  const mt::InstrType t = app_.project().instruments[target].type;
  if (page == kPgMatrix && t != mt::InstrType::Kit) {
    for (int i=0;i<mt::kModRoutes;++i) if (strcmp(label,matrixDepthNames[i])==0) {
      Param row = {matrixDepthNames[i],
        [this,target,i](char* o,int size) { snprintf(o,size,"%+d",app_.project().instruments[target].mod[i].amount); },
        [this,target,i](int d) { auto& amount=app_.project().instruments[target].mod[i].amount; amount=clampi(amount+d,-64,63); }};
      return turnRow(&row,1,label,mt::kKnobLabel-1,delta,val,n);
    }
    return false;
  }
  int count = 0;
  Param* const rows = rowsFor(t, page, count);
  if (!rows) return false;
  const int savedInstr = instr_;
  const mt::InstrType savedShown = shown_;
  instr_ = target;
  shown_ = t;
  relabel();  // the macro names of that instrument's machine
  // Existing projects may have learned the former SENV label before its destination became selectable.
  if (t == mt::InstrType::Synth && page == kPgType2 && strcmp(label, "Env>Shp") == 0) label = "Env amt";
  const bool ok = turnRow(rows, count, label, mt::kKnobLabel - 1, delta, val, n);
  instr_ = savedInstr;
  shown_ = savedShown;
  relabel();
  if (ok && target == instr_) syncParams();  // the shown instrument: a Type edit shows other rows
  return ok;
}

bool InstScreen::trackKey(int n, bool shift) {
  if (shift || recShown() || presets_.isOpen() || samplePicker_.isOpen() || wtMake_.isOpen() || extract_.isOpen() || bounce_.isOpen() || !onEditor()) return false;
  editor_.playSlice(n);
  return true;
}

void InstScreen::preview() {
  // Through the current track's insert when that track plays this instrument.
  const int t = app_.curTrack();
  const uint8_t ins = app_.project().tracks[t].instr == instr_ ? static_cast<uint8_t>(t) : mt::kTracks;
  const uint8_t note=onEditor()?editor_.previewNote():kPreviewNote;
  if (note>127) editor_.playSlice(0);
  else audio::preview(static_cast<uint8_t>(instr_),note,ins);
}

void InstScreen::onInput(const hw::InputEvent& ev) {
  if (recShown()) {
    app_.rec().onInput(ev);
    return;
  }
  if (presets_.isOpen()) {
    presets_.onInput(ev);
    return;
  }
  if (extract_.isOpen()) {
    extract_.onInput(ev);
    return;
  }
  if (wtMake_.isOpen()) {
    wtMake_.onInput(ev);
    return;
  }
  if (bounce_.isOpen()) {
    bounce_.onInput(ev);
    return;
  }
  if (wt_.isOpen()) {
    wt_.onInput(ev);
    return;
  }
  if (samplePicker_.isOpen()) {
    samplePicker_.onInput(ev);
    return;
  }
  if (ev.type == hw::InputType::EncClick && tableOsc() >= 0) {
    openTables(tableOsc());
    return;
  }
  if (ev.type == hw::InputType::EncClick && onEditor() && editor_.onSampleRow()) {
    openSamplePicker(-1);
    return;
  }
  if (ev.type == hw::InputType::EncClick && !list_.editing() && !list_.barSelected()) {
    const int ln = kitSampleLane(list_.sel());
    if (ln >= 0) {
      openSamplePicker(ln);
      return;
    }
  }
  if (ev.type == hw::InputType::EncClick && !list_.editing() && viewRow(list_.sel())) {
    wave_.toggleLive();
    return;
  }
  const bool wasName = nameEdit();
  if (ev.type == hw::InputType::EncLong) {
    if (ev.shift) presetMenu();
    else preview();
    return;
  }
  if (ev.type == hw::InputType::EncTurn) {
    if (wasName) {
      if (moveNameCaret(ev)) namePos_ = clampi(namePos_ + ev.delta, 0, kNameLen - 1);
      else list_.edit(hw::editDirection(ev));
      return;
    }
    if (ev.shift && !(onEditor() ? editor_.editing() : list_.editing())
#ifdef DTRK_BRICK
        && !(onEditor() && editor_.onMarkerRow() && ev.axis == hw::InputAxis::Horizontal && !ev.physicalShift)
#endif
    ) {
      changeInstr(ev.delta);
      return;
    }
  }
  if (ev.type == hw::InputType::EditTurn && page_ == kPgMain && list_.sel() == kName && list_.holdEdit()) {
    if (moveNameCaret(ev)) namePos_ = clampi(namePos_ + ev.delta, 0, kNameLen - 1);
    else list_.edit(hw::editDirection(ev));
    return;
  }
  const int ov = onEditor() ? editor_.onInput(ev) : list_.onInput(ev);
  if (ov) {
    showPage(physPage() + ov, true);  // A + turn on the page bar
    return;
  }
  if (wasName && !nameEdit()) leaveEdit();
}

// B + Shift + turn: the previous / next page (not over the browsers); the cursor stays on the page bar.
void InstScreen::onPage(int d) {
  if (recShown() || presets_.isOpen() || wt_.isOpen() || samplePicker_.isOpen() || wtMake_.isOpen() || extract_.isOpen() || bounce_.isOpen()) return;
  showPage(physPage() + d, onEditor() ? editor_.barSelected() : list_.barSelected());
}

bool InstScreen::onPlay() {
  if (extract_.isOpen()) { extract_.cancel(); return true; }
  if (recShown() || presets_.isOpen() || wtMake_.isOpen() || extract_.isOpen() || bounce_.isOpen()) return false;
  if (samplePicker_.isOpen()) return samplePicker_.onPlay();
  return wt_.isOpen() && wt_.onPlay();
}

// B: the browser's long press (up a folder / back / close), else leaves the edit with the value kept.
void InstScreen::onBack() {
  if (recShown()) app_.rec().stop();  // a take: saved and bound (the window stays); none: it closes
  else if (presets_.isOpen()) presets_.onInput({hw::InputType::EncLong, 0, false});
  else if (extract_.isOpen()) extract_.onInput({hw::InputType::EncLong, 0, false});
  else if (wtMake_.isOpen()) wtMake_.onInput({hw::InputType::EncLong, 0, false});
  else if (bounce_.isOpen()) bounce_.onInput({hw::InputType::EncLong, 0, false});
  else if (wt_.isOpen()) wt_.onInput({hw::InputType::EncLong, 0, false});
  else if (samplePicker_.isOpen()) samplePicker_.onInput({hw::InputType::EncLong, 0, false});
  else if (onEditor() ? editor_.editing() : list_.editing()) leaveEdit();
}

void InstScreen::onTouch(const TouchEvent& ev) {
  if (recShown()) {
    app_.rec().onTouch(ev);
    return;
  }
  if (presets_.isOpen()) {
    presets_.onTouch(ev);
    return;
  }
  if (extract_.isOpen()) {
    extract_.onTouch(ev);
    return;
  }
  if (wtMake_.isOpen()) {
    wtMake_.onTouch(ev);
    return;
  }
  if (bounce_.isOpen()) {
    bounce_.onTouch(ev);
    return;
  }
  if (wt_.isOpen()) {
    wt_.onTouch(ev);
    return;
  }
  if (samplePicker_.isOpen()) {
    samplePicker_.onTouch(ev);
    return;
  }
  if (ev.type == TouchType::Tap && ev.y < y0_ + kHeaderH) {
    if (ev.x < kLeftX1) changeInstr(-1);
    else if (ev.x >= kRightX0 && ev.x < kRightX1) changeInstr(1);
    else if (ev.x >= kPresetX0 && ev.x < kPresetX1) presetMenu();
    else if (ev.x >= kPrevX0 && ev.x < kPrevX1) preview();
    return;
  }
  if (ev.y >= y0_ + kHeaderH && ev.y < y0_ + kHeaderH + kPageBarH && ev.type != TouchType::Drag &&
      ev.type != TouchType::HDrag) {
    if (ev.type == TouchType::Tap) showPage(ev.x / pageW(), true);
    return;
  }
  // The graph footer and the View row toggle local preview time without editing the instrument.
  const int waveTop = y0_ + kHeaderH + kPageBarH + kWaveY;
  if (ev.type == TouchType::Tap && synth() && (page_ == kPgType || page_ == kPgType2) &&
      ev.x >= kWaveX && ev.x < kWaveX + kWaveW && ev.y >= waveTop && ev.y < waveTop + kWaveH) {
    if (ev.y >= waveTop + kWaveH - kWaveToggleH) wave_.toggleLive();
    return;
  }
  if (ev.type == TouchType::Tap && !list_.editing() && viewRow(list_.rowAt(ev.y))) {
    list_.setSel(list_.rowAt(ev.y));
    wave_.toggleLive();
    return;
  }
  // Tap on a character of the name being edited moves the name cursor.
  if (ev.type == TouchType::Tap && nameEdit() && list_.rowAt(ev.y) == kName && ev.x >= ParamList::kValueX &&
      ev.x < ParamList::kValueX + kNameLen * kCharW) {
    namePos_ = (ev.x - ParamList::kValueX) / kCharW;
    return;
  }
  // Tap on a Table row (SYNTH OSC): the table picker.
  if (ev.type == TouchType::Tap && synth() && page_ == kPgType) {
    const int r = list_.rowAt(ev.y);
    if (r >= 0 && (kCommon + r == kTable1 || kCommon + r == kTable2)) {
      list_.setSel(r);
      openTables(kCommon + r == kTable2 ? 1 : 0);
      return;
    }
  }
  // Tap on the Sample row (SMPL or KIT lane): the sample picker.
  if (ev.type == TouchType::Tap && onEditor() && editor_.isSampleRowAt(ev.y)) {
    editor_.selectSampleRow();
    openSamplePicker(-1);
    return;
  }
  if (ev.type == TouchType::Tap && kit() && (page_ == kPgType || page_ == kPgType2)) {
    const int r = list_.rowAt(ev.y);
    const int ln = kitSampleLane(r);
    if (ln >= 0) {
      list_.setSel(r);
      openSamplePicker(ln);
      return;
    }
  }
  const bool wasName = nameEdit();
  if (onEditor()) editor_.onTouch(ev);
  else list_.onTouch(ev);
  if (wasName && !nameEdit()) leaveEdit();
}

void InstScreen::drawPageBar(LGFX_Sprite& s, int y) {
  static const char* const kTypeNames[] = {"OSC", "SMPL", "FM", "DRUM", "OSC", "LANES", "LOFI", "", "RES"};
  static_assert(sizeof(kTypeNames) / sizeof(kTypeNames[0]) == static_cast<int>(mt::InstrType::Count), "type page names");
  const int t = static_cast<int>(shown_);
  const char* names[] = {"MAIN", "ENV", kTypeNames[t < static_cast<int>(mt::InstrType::Count) ? t : 0], "MOD", "FILT", "LFO", "MATRIX"};
  if (kit()) names[kPgType] = "LN1-8", names[kPgType2] = "LN9-16";
  const int ty = y + (kPageBarH - 4 - kCharH) / 2;
  const int n = pageCount(), w = pageW(), cur = physPage();
  for (int i = 0; i < n; ++i) {
    const char* name = names[logicalPage(i)];
    const bool on = i == cur;
    s.fillRect(i * w + 1, y, w - 2, kPageBarH - 4, on ? kPlayBg : kBeatBg);
    s.setTextColor(on ? kCursor : kDim);
    s.drawString(name, i * w + (w - static_cast<int>(strlen(name)) * kCharW) / 2, ty);
  }
  if (onEditor() ? editor_.barSelected() : list_.barSelected()) PageBar::drawFocus(s, y, kPageBarH);
}

void InstScreen::drawEnv(LGFX_Sprite& s, int y) {
  // Segment widths are logarithmic; the largest time gets a third of the available room.
  constexpr int kRoom = (kEnvX1 - kEnvX0 - kEnvHold) / 3;
  const mt::Instrument& m = inst();
  const bool syn = m.type == mt::InstrType::Synth;
  const float kMaxLog = log2f(1.f + (syn ? mt::synAttackMs(127) : 10000));
  auto w = [&](unsigned ms) { return static_cast<int>(log2f(1.f + ms) * kRoom / kMaxLog + 0.5f); };
  const int top = y + kEnvY0, bot = y + kEnvY1;
  const int sy = bot - m.sustain * (bot - top) / 127;
  const Param& a = typeRows()[kAttack];
  const uint16_t c = a.dim && a.dim() ? kDim : kText;
  const int x1 = kEnvX0 + w(syn ? mt::synAttackMs(m.attack) : mt::envTimeMs(m.attack));
  const int x2 = x1 + w(syn ? mt::synDecaySpanMs(m.decay) : mt::envTimeMs(m.decay));
  const int x3 = x2 + kEnvHold;
  const int x4 = x3 + w(syn ? mt::synDecaySpanMs(m.release) : mt::envTimeMs(m.release));
  auto fall = [&](int from, int to, int high, int low) {
    if (!syn || to <= from) { s.drawLine(from, high, to, low, c); return; }
    int last = high;
    for (int x = from + 1; x <= to; ++x) {
      const float u = static_cast<float>(x - from) / (to - from);
      const float curve = (expf(-4.f * u) - .01831564f) * 1.01865736f;
      const int next = low + static_cast<int>((high - low) * curve);
      s.drawLine(x - 1, last, x, next, c);
      last = next;
    }
  };
  s.drawLine(kEnvX0, bot, x1, top, c);
  fall(x1, x2, top, sy);
  s.drawLine(x2, sy, x3, sy, c);
  fall(x3, x4, sy, bot);
}

void InstScreen::drawOsc(LGFX_Sprite& s, int y) {
  wave_.draw(s, inst(), kWaveX, y + kWaveY, kWaveW, kWaveH, page_ == kPgType2, millis());
}

void InstScreen::draw(LGFX_Sprite& s, int y0, int) {
  y0_ = y0;
  if (recShown()) {
    app_.rec().draw(s, y0);
    return;
  }
  if (presets_.isOpen()) {
    presets_.draw(s, y0);
    return;
  }
  if (wt_.isOpen()) {
    wt_.draw(s, y0);
    return;
  }
  if (samplePicker_.isOpen()) {
    samplePicker_.draw(s, y0);
    return;
  }
  if (extract_.isOpen()) {
    extract_.draw(s, y0);
    return;
  }
  if (wtMake_.isOpen()) {
    wtMake_.draw(s, y0);
    return;
  }
  if (bounce_.isOpen()) {
    bounce_.draw(s, y0);
    return;
  }
  char buf[48];
  const int cy = y0 + kHeaderH / 2;
  const int ty = y0 + (kHeaderH - 4 - kCharH) / 2;
  s.fillRect(0, y0, kScreenW, kHeaderH - 4, kBeatBg);
  s.fillTriangle(24, cy - 2, 36, cy - 9, 36, cy + 5, kCursor);
  s.fillTriangle(kRightX0 + 24, cy - 2, kRightX0 + 12, cy - 9, kRightX0 + 12, cy + 5, kCursor);
  const int tr = app_.curTrack();
  const auto use = mt::instrumentUse(app_.project(), instr_, tr);
  char relation[20];
  snprintf(relation, sizeof(relation), !use.current ? "NOT ON T%02d" : use.currentViaKit ? "T%02d/KIT" : "T%02d", tr + 1);
  if (use.count > 1) snprintf(buf, sizeof(buf), "I%02d %s %s x%d", instr_ + 1, inst().name, relation, use.count);
  else snprintf(buf, sizeof(buf), "I%02d %s %s", instr_ + 1, inst().name, relation);
  s.setTextColor(kText);
  const int mid = (kLeftX1 + kRightX0) / 2;
  s.drawString(buf, mid - static_cast<int>(strlen(buf)) * kCharW / 2, ty);
  s.fillRect(kPresetX0, y0 + 2, kPresetX1 - kPresetX0, kHeaderH - 8, kPlayBg);
  s.fillRect(kPrevX0, y0 + 2, kPrevX1 - kPrevX0, kHeaderH - 8, kPlayBg);
  s.setTextColor(kCursor);
  s.drawString("PRESET", kPresetX0 + (kPresetX1 - kPresetX0 - 6 * kCharW) / 2, ty);
  s.drawString("PREVIEW", kPrevX0 + (kPrevX1 - kPrevX0 - 7 * kCharW) / 2, ty);

  drawPageBar(s, y0 + kHeaderH);
  const int ly = y0 + kHeaderH + kPageBarH;
  relabel();
  if (onEditor()) {
    editor_.draw(s, ly);
  } else {
    list_.draw(s, ly);
    if (page_ == kPgEnv) drawEnv(s, ly);
    else if (synth() && (page_ == kPgType || page_ == kPgType2)) drawOsc(s, ly);
  }
  if (nameEdit()) {
    const int uy = list_.rowY(kName) + (ParamList::kRowH + kCharH) / 2;
    s.fillRect(ParamList::kValueX + namePos_ * kCharW, uy, kCharW, 2, kEditCursor);
  }
}

}  // namespace ui
