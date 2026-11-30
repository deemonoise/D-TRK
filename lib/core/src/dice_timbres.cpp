#include "dice_score.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace mt::dice_detail {
namespace {

using T = Tone;
using S = Style;
using P = Pulse;
using A = Accent;
using O = SynOsc;
using DK = DrumKitStyle;

int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void named(Instrument& instrument, const char* name) {
  std::snprintf(instrument.name, sizeof(instrument.name), "%s", name);
}

void filtered(Instrument& instrument, FltMode mode, int cutoff, int reso, int envelope, int decay) {
  instrument.fltMode = static_cast<uint8_t>(mode);
  instrument.cutoff = static_cast<uint8_t>(clampi(cutoff, 0, 127));
  instrument.reso = static_cast<uint8_t>(clampi(reso, 0, 127));
  instrument.fenv = static_cast<int8_t>(clampi(envelope, -64, 63));
  instrument.fDec = static_cast<uint8_t>(clampi(decay, 0, 127));
}

void oscillator(Instrument& patch, SynOsc first, SynOsc second, int mix, int semi, int detune = 64) {
  patch.synOsc[0] = uint8_t(first);
  patch.synOsc[1] = uint8_t(second);
  patch.synSemi = static_cast<int8_t>(clampi(semi, -24, 24));
  patch.macro[kMacMix] = static_cast<uint8_t>(clampi(mix, 0, 127));
  patch.macro[kMacDet] = static_cast<uint8_t>(clampi(detune, 0, 127));
  patch.macro[kMacSenv] = 64;
}

void setWt(Instrument& patch, int idx, const char* wtName, int shape) {
  patch.synOsc[idx] = uint8_t(SynOsc::Wt);
  std::snprintf(patch.synWt[idx], sizeof(patch.synWt[idx]), "%s", wtName);
  patch.macro[idx == 0 ? kMacShp1 : kMacShp2] = static_cast<uint8_t>(clampi(shape, 0, 127));
}

void envelope(Instrument& patch, int attack, int decay, int sustain, int release) {
  patch.attack = static_cast<uint8_t>(clampi(attack, 0, 127));
  patch.decay = static_cast<uint8_t>(clampi(decay, 0, 127));
  patch.sustain = static_cast<uint8_t>(clampi(sustain, 0, 127));
  patch.release = static_cast<uint8_t>(clampi(release, 0, 127));
}

void lfo(Instrument& patch, LfoDest target, LfoWave wave, int division, int depth,
         uint8_t sync = kLfoTempo | kLfoFree) {
  patch.lfoDest = uint8_t(target);
  patch.lfoWave = uint8_t(wave);
  patch.lfoRate = static_cast<uint8_t>(clampi(division, 0, 127));
  patch.lfoDepth = static_cast<int8_t>(clampi(depth, -64, 63));
  patch.lfoSync = sync;
}

void lfo2(Instrument& patch, int slot, LfoDest target, LfoWave wave, int division, int depth,
          uint8_t sync = kLfoTempo | kLfoFree) {
  patch.lfo[slot] = {uint8_t(wave), static_cast<uint8_t>(clampi(division, 0, 127)),
                     static_cast<int8_t>(clampi(depth, -64, 63)), uint8_t(target), sync};
}

void setDrum(Instrument& m, DrumMachine machine, const char* name, int vol, int dec,
             int col = -1, int shp = -1, int swp = -1, int con = -1) {
  instrSetType(m, InstrType::Drum);
  drumSetMachine(m, uint8_t(machine));
  named(m, name);
  m.vol = static_cast<uint8_t>(clampi(vol, 0, 127));
  m.send = 0;
  m.rsend = 0;
  m.macro[kMacDec] = static_cast<uint8_t>(clampi(dec, 1, 127));
  if (col >= 0) m.macro[kMacCol] = static_cast<uint8_t>(clampi(col, 0, 127));
  if (shp >= 0) m.macro[kMacShp] = static_cast<uint8_t>(clampi(shp, 0, 127));
  if (swp >= 0) m.macro[kMacSwp] = static_cast<uint8_t>(clampi(swp, 0, 127));
  if (con >= 0) m.macro[kMacCon] = static_cast<uint8_t>(clampi(con, 0, 127));
}

void setFmDrum(Instrument& m, FmMachine machine, const char* name, int vol) {
  instrSetType(m, InstrType::Fm);
  fmSetMachine(m, uint8_t(machine));
  named(m, name);
  m.vol = static_cast<uint8_t>(clampi(vol, 0, 127));
  m.send = 0;
  m.rsend = 0;
}

// -----------------------------------------------------------------------------
// 6-lane genre-authentic Drum Kit Builder
// Lane 0: Kick
// Lane 1: Snare / Clap
// Lane 2: Closed Hat
// Lane 3: Open Hat / Ride / Accent (Clicks & Cuts uses Rsx here)
// Lane 4: Perc / Tom / Rim / Metal / Clap Layer
// Lane 5: Ghost Snare / High Conga / Click
// -----------------------------------------------------------------------------
void buildKitLane(Instrument& hit, uint8_t& laneVol, const Score& style, const StyleProfile& prof,
                  int lane, int kv, int shade) {
  const auto kit = prof.kit;
  const int ds = shade / 3;  // subtle ±5 micro-variation
  laneVol = 100;

  if (lane == 0) {  // KICK
    laneVol = 110;
    switch (kit) {
      case DK::PsyTight:
        if (kv == 2) {
          setFmDrum(hit, FmMachine::BdModern, "PSY BD", 104);
          hit.fmParam[0] = clampi(58 + ds, 46, 70);
          hit.fmParam[1] = clampi(84 + ds, 70, 100);
          hit.fmParam[2] = 96;
          hit.fmParam[3] = clampi(32 + ds, 22, 46);
          hit.fmParam[5] = 74;
          hit.fmParam[6] = 10;
        } else {
          const auto m = kv == 1 ? DrumMachine::Bd9 : DrumMachine::Bds;
          setDrum(hit, m, "KICK", 112, clampi(style.kickDecay - 8 + ds, 42, 76),
                  clampi(48 + ds, 30, 72), kv == 3 ? 28 : 14, clampi(44 + ds, 24, 68), 26);
        }
        break;
      case DK::DubMinimal:
        setDrum(hit, kv == 2 ? DrumMachine::Bda : DrumMachine::Bd8, "DUB BD", 112,
                clampi(style.kickDecay + ds, 38, 72), clampi(24 + ds, 12, 40), 10, 34, 34);
        filtered(hit, FltMode::Lp, clampi(92 + ds, 78, 108), 8, 0, 0);
        hit.rsend = style.style == S::DubTechno ? 8 : 0;
        break;
      case DK::HardIndustrial:
        if (style.style == S::Gabber || style.style == S::IndustrialHardcore) {
          setDrum(hit, DrumMachine::Bd9, "GAB BD", 96, clampi(style.kickDecay + ds, 76, 108),
                  clampi(82 + ds, 66, 105), clampi(94 + (kv & 1) * 10, 86, 114), 72, 34);
          filtered(hit, FltMode::Lp, 114, 16, 0, 0);
        } else {
          const auto m = kv == 1 ? DrumMachine::Bds : (kv == 2 ? DrumMachine::Bda : DrumMachine::Bd9);
          setDrum(hit, m, "IND BD", 106, clampi(style.kickDecay + ds, 58, 92),
                  clampi(64 + ds, 44, 86), clampi(48 + (kv & 1) * 18, 28, 80), 54, 32);
          filtered(hit, FltMode::Lp, 108, 10, 0, 0);
        }
        break;
      case DK::DnBLiquid:
        setDrum(hit, kv == 1 ? DrumMachine::Bda : DrumMachine::Bd8, "LIQ BD", 110,
                clampi(style.kickDecay + ds, 38, 62), 34, 14, 42, 30);
        filtered(hit, FltMode::Lp, 106, 0, 0, 0);
        break;
      case DK::DnBHeavy:
        if (kv == 2) {
          setFmDrum(hit, FmMachine::BdModern, "DNB BD", 104);
          hit.fmParam[0] = clampi(62 + ds, 52, 74);
          hit.fmParam[1] = 82;
          hit.fmParam[2] = 104;
          hit.fmParam[3] = 44;
          hit.fmParam[5] = 78;
          hit.fmParam[6] = 14;
        } else {
          setDrum(hit, kv == 3 ? DrumMachine::Bds : DrumMachine::Bd9, "DNB BD", 112,
                  clampi(style.kickDecay + ds, 40, 62), clampi(66 + ds, 48, 86),
                  style.style == S::Neurofunk ? 42 : 20, 56, 28);
        }
        break;
      case DK::JungleBreak:
        setDrum(hit, (kv & 1) ? DrumMachine::Bd9 : DrumMachine::Bd8, "BRK BD", 110,
                clampi(style.kickDecay + ds, 40, 66), 44, 22, 46, 36);
        filtered(hit, FltMode::Lp, 104, 6, 0, 0);
        break;
      case DK::GarageSwing:
        setDrum(hit, kv == 1 ? DrumMachine::Bd9 : DrumMachine::Bd8, "UKG BD", 110,
                clampi(style.kickDecay + ds, 40, 64), 38, 15, 42, 34);
        filtered(hit, FltMode::Lp, 108, 0, 0, 0);
        break;
      case DK::Classic808:
        setDrum(hit, kv == 2 ? DrumMachine::Bd9 : DrumMachine::Bd8, "808 BD", 112,
                clampi(style.kickDecay + ds, 46, 74), clampi(36 + ds, 20, 56), 14, 44, 34);
        filtered(hit, FltMode::Lp, 106, 0, 0, 0);
        break;
      case DK::IdmMicro:
        if (style.style == S::ClicksCuts) {
          setDrum(hit, DrumMachine::Bd8, "CLK BD", 88, clampi(24 + ds, 16, 34), 60, 10, 74, 16);
          laneVol = 92;
        } else {
          setDrum(hit, (kv & 1) ? DrumMachine::Bds : DrumMachine::Bd9, "IDM BD", 104,
                  clampi(style.kickDecay + ds, 32, 56), 54, 26, 72, 22);
        }
        break;
      case DK::AmbientSoft:
        setDrum(hit, DrumMachine::Bd8, "AMB BD", 74, 52, 16, 0, 22, 40);
        filtered(hit, FltMode::Lp, 68, 0, 0, 0);
        hit.rsend = 38;
        laneVol = 72;
        break;
      case DK::DarkwaveDrum:
        setDrum(hit, (kv & 1) ? DrumMachine::Bd8 : DrumMachine::Bd9, "DW BD", 108,
                clampi(style.kickDecay + ds, 46, 66), 48, 16, 48, 34);
        hit.rsend = 14;
        break;
      case DK::Hardgroove:
      case DK::Club909:
      default:
        setDrum(hit, kv == 3 ? DrumMachine::Bda : DrumMachine::Bd9, "909 BD", 112,
                clampi(style.kickDecay + ds, 48, 86), clampi(56 + ds, 36, 78),
                style.style == S::WarehouseTechno ? 34 : 18, 52, 32);
        filtered(hit, FltMode::Lp, 112, 8, 0, 0);
        break;
    }
    return;
  }

  if (lane == 1) {  // SNARE / CLAP
    laneVol = 98;
    switch (kit) {
      case DK::Classic808:
        if (style.style == S::AcidHouse && (kv & 1)) {
          setDrum(hit, DrumMachine::Cp8, "808 CP", 96, clampi(62 + ds, 44, 80), 56, 66, 56, 62);
        } else {
          setDrum(hit, kv == 2 ? DrumMachine::Sd9 : DrumMachine::Sd8, "808 SD", 96,
                  clampi(46 + ds, 34, 62), 62, 86, 36, 56);
        }
        hit.rsend = 12;
        break;
      case DK::DubMinimal:
        setDrum(hit, (kv & 1) ? DrumMachine::Cp8 : DrumMachine::Rs9, "DUB CP", 86,
                clampi(52 + ds, 36, 72), 46, 62, 48, 66);
        filtered(hit, FltMode::Lp, 98, 0, 0, 0);
        hit.send = 18;
        hit.rsend = 22;
        laneVol = 86;
        break;
      case DK::PsyTight:
        setDrum(hit, (kv & 1) ? DrumMachine::Sd9 : DrumMachine::Cp9, "PSY SD", 90,
                clampi(34 + ds, 24, 48), 72, 84, 40, 48);
        hit.rsend = 10;
        break;
      case DK::DnBLiquid:
        setDrum(hit, kv == 2 ? DrumMachine::Sda : DrumMachine::Sd8, "LIQ SD", 96,
                clampi(48 + ds, 36, 64), 66, 86, 34, 60);
        hit.rsend = 18;
        break;
      case DK::DnBHeavy:
        if (kv == 2) {
          setFmDrum(hit, FmMachine::SdBasic, "DNB SD", 94);
          hit.fmParam[0] = clampi(66 + ds, 56, 78);
          hit.fmParam[3] = 52;
          hit.fmParam[5] = 86;
        } else {
          setDrum(hit, kv == 3 ? DrumMachine::Sds : DrumMachine::Sd9, "DNB SD", 100,
                  clampi(46 + ds, 36, 60), clampi(78 + ds, 60, 96), 94, 44, 52);
        }
        hit.rsend = 12;
        break;
      case DK::JungleBreak:
        setDrum(hit, (kv & 1) ? DrumMachine::Sda : DrumMachine::Sd8, "AMEN SD", 98,
                clampi(42 + ds, 32, 56), 72, 88, 42, 48);
        hit.transpose = static_cast<int8_t>(2 + (kv & 3));  // crisp pitched breakbeat snare
        filtered(hit, FltMode::Lp, 114, 0, 0, 0);
        hit.rsend = 10;
        break;
      case DK::GarageSwing:
        setDrum(hit, (kv & 1) ? DrumMachine::Cp8 : DrumMachine::Sd9, "UKG SD", 94,
                clampi(38 + ds, 26, 52), 74, 82, 42, 46);
        hit.transpose = (kv & 1) ? 0 : 2;
        hit.rsend = 14;
        break;
      case DK::HardIndustrial:
        setDrum(hit, (kv & 1) ? DrumMachine::Sds : DrumMachine::Sd9, "IND SD", 94,
                clampi(56 + ds, 40, 74), 84, 112, 46, 58);
        hit.rsend = 22;
        break;
      case DK::IdmMicro:
        setDrum(hit, (kv & 1) ? DrumMachine::Sds : DrumMachine::Sd8, "IDM SD", 88,
                clampi(28 + ds, 18, 42), 82, 94, 58, 32);
        hit.rsend = 10;
        break;
      case DK::AmbientSoft:
        setDrum(hit, DrumMachine::Sd8, "SOFT SD", 64, 44, 40, 60, 20, 40);
        filtered(hit, FltMode::Lp, 82, 0, 0, 0);
        hit.rsend = 44;
        laneVol = 64;
        break;
      case DK::DarkwaveDrum:
        setDrum(hit, DrumMachine::Sd8, "DW SD", 94, clampi(58 + ds, 44, 72), 62, 92, 32, 68);
        hit.rsend = 30;
        break;
      case DK::Hardgroove:
      case DK::Club909:
      default:
        setDrum(hit, (kv == 1 || style.style == S::Uplifting || style.style == S::HappyHardcore)
                         ? DrumMachine::Cp9
                         : DrumMachine::Sd9,
                "909 SD", 98, clampi(48 + ds, 34, 66), 68, 86, 40, 56);
        hit.rsend = 14;
        break;
    }
    return;
  }

  if (lane == 2) {  // CLOSED HAT
    laneVol = 72;
    switch (kit) {
      case DK::Classic808:
      case DK::DubMinimal:
      case DK::GarageSwing:
        setDrum(hit, (kv == 2) ? DrumMachine::Hhr : DrumMachine::Hh8, "CH 808", 68,
                clampi(22 + ds, 14, 34), 68, 52, 64, 44);
        filtered(hit, FltMode::Lp, 114, 0, 0, 0);
        break;
      case DK::PsyTight:
        setDrum(hit, (kv & 1) ? DrumMachine::Hh8 : DrumMachine::Hh9, "PSY CH", 66,
                clampi(18 + ds, 12, 28), 76, 44, 68, 38);
        break;
      case DK::IdmMicro:
        if (kv == 2) {
          setFmDrum(hit, FmMachine::HhBasic, "FM CH", 64);
          hit.fmParam[3] = 24;
        } else {
          setDrum(hit, DrumMachine::Hh8, "IDM CH", 64, clampi(12 + ds, 6, 22), 84, 56, 76, 24);
        }
        break;
      case DK::AmbientSoft:
        setDrum(hit, DrumMachine::Hh8, "AIR CH", 52, 24, 58, 70, 64, 42);
        filtered(hit, FltMode::Lp, 98, 0, 0, 0);
        hit.rsend = 32;
        laneVol = 54;
        break;
      default:
        setDrum(hit, (kv == 3) ? DrumMachine::Hhr : DrumMachine::Hh9, "CH 909", 70,
                clampi(24 + ds, 15, 36), 68, 50, 64, 48);
        filtered(hit, FltMode::Lp, 116, 0, 0, 0);
        break;
    }
    return;
  }

  if (lane == 3) {  // OPEN HAT / RIDE / STYLE ACCENT
    // Preserve Clicks & Cuts RSX contract and Dub Techno subtle soft-hat contract.
    if (style.style == S::ClicksCuts) {
      setDrum(hit, DrumMachine::Rsx, "CLICK", 66, 36, 70, 50, 0, 0);
      filtered(hit, FltMode::Lp, 106, 0, 0, 0);
      laneVol = 56;
      return;
    }
    if (kit == DK::DubMinimal) {
      setDrum(hit, (kv & 1) ? DrumMachine::Hhr : DrumMachine::Hh8, "SOFT OH", 58,
              clampi(54 + ds, 40, 70), 60, 54, 64, 54);
      filtered(hit, FltMode::Lp, 102, 0, 0, 0);
      hit.rsend = 14;
      laneVol = 46;  // stays cleanly under 60 for subtle Dub/Minimal top
      return;
    }
    laneVol = 58;
    switch (kit) {
      case DK::DnBLiquid:
      case DK::DnBHeavy:
      case DK::JungleBreak:
        if (kv & 1) {
          setDrum(hit, DrumMachine::Cy9, "RIDE", 60, clampi(72 + ds, 56, 88), 66, 0, 64, 58);
          filtered(hit, FltMode::Lp, 112, 0, 0, 0);
        } else {
          setDrum(hit, DrumMachine::Hh9, "OPEN HH", 64, clampi(68 + ds, 52, 84), 66, 56, 64, 56);
          filtered(hit, FltMode::Lp, 112, 0, 0, 0);
        }
        break;
      case DK::GarageSwing:
        setDrum(hit, DrumMachine::Hh8, "SHAKER", 62, clampi(42 + ds, 30, 58), 72, 104, 64, 44);
        filtered(hit, FltMode::Lp, 108, 0, 0, 0);
        laneVol = 54;
        break;
      case DK::HardIndustrial:
        if (kv == 1) {
          setFmDrum(hit, FmMachine::CyAlloy, "METAL", 58);
          hit.fmParam[3] = 56;
          hit.fmParam[5] = 44;
          hit.rsend = 20;
        } else {
          setDrum(hit, DrumMachine::Hh9, "OH 909", 64, clampi(66 + ds, 48, 82), 78, 60, 68, 56);
        }
        break;
      case DK::PsyTight:
        setDrum(hit, DrumMachine::Hh9, "PSY OH", 62, clampi(52 + ds, 38, 66), 72, 62, 66, 52);
        filtered(hit, FltMode::Lp, 108, 0, 0, 0);
        laneVol = 50;
        break;
      case DK::AmbientSoft:
        setFmDrum(hit, FmMachine::CyAlloy, "SHIMMER", 48);
        hit.fmParam[3] = 86;
        hit.fmParam[5] = 26;
        filtered(hit, FltMode::Lp, 94, 0, 0, 0);
        hit.rsend = 46;
        laneVol = 48;
        break;
      default:
        setDrum(hit, (kv & 1) ? DrumMachine::Hh8 : DrumMachine::Hh9, "OPEN HH", 64,
                clampi(68 + ds, 52, 86), 64, 54, 64, 58);
        filtered(hit, FltMode::Lp, 112, 0, 0, 0);
        break;
    }
    return;
  }

  if (lane == 4) {  // PERC / TOM / RIM / METAL / CLAP LAYER
    laneVol = 58;
    switch (kit) {
      case DK::Hardgroove:
        setDrum(hit, DrumMachine::Tom8, "CONGA L", 78, clampi(52 + ds, 40, 64), 0, 12, 34, 42);
        hit.transpose = static_cast<int8_t>(2 + (kv & 3));
        laneVol = 68;
        break;
      case DK::GarageSwing:
        setDrum(hit, (kv & 1) ? DrumMachine::Rs8 : DrumMachine::Rs9, "RIMSHOT", 74, 52, 58, 52, 24, 0);
        hit.rsend = 12;
        laneVol = 62;
        break;
      case DK::DubMinimal:
        setDrum(hit, DrumMachine::Rs8, "DUB RIM", 66, 56, 48, 42, 22, 0);
        filtered(hit, FltMode::Lp, 98, 0, 0, 0);
        hit.send = 34;
        hit.rsend = 22;
        laneVol = 54;
        break;
      case DK::HardIndustrial:
      case DK::PsyTight:
        setFmDrum(hit, FmMachine::PcCarbon, "FM PERC", 68);
        hit.fmParam[0] = clampi(56 + kv * 7 + ds, 38, 92);
        hit.fmParam[3] = 38;
        hit.fmParam[5] = 74;
        filtered(hit, FltMode::Bp, 88, 12, 0, 0);
        hit.rsend = 18;
        laneVol = 56;
        break;
      case DK::IdmMicro:
        setDrum(hit, (kv & 1) ? DrumMachine::Cl8 : DrumMachine::Rsx, "MICRO", 66, 26, 76, 42, 34, 0);
        laneVol = 56;
        break;
      case DK::Classic808:
        setDrum(hit, (kv & 1) ? DrumMachine::Cb8 : DrumMachine::Tom8, "808 PRC", 70, 50, 40, 30, 36, 40);
        hit.transpose = (kv & 1) ? 0 : 7;
        filtered(hit, FltMode::Lp, 102, 0, 0, 0);
        laneVol = 56;
        break;
      case DK::AmbientSoft:
        setDrum(hit, DrumMachine::Cl8, "SOFT CL", 48, 42, 50, 20, 20, 0);
        hit.rsend = 48;
        hit.send = 26;
        laneVol = 44;
        break;
      case DK::DnBLiquid:
      case DK::DnBHeavy:
      case DK::JungleBreak:
        setDrum(hit, (kv & 1) ? DrumMachine::Tom9 : DrumMachine::Cp8, "BRK PRC", 70, 44, 54, 48, 40, 44);
        filtered(hit, FltMode::Lp, 104, 0, 0, 0);
        laneVol = 56;
        break;
      default:
        setDrum(hit, (kv & 1) ? DrumMachine::Tom9 : DrumMachine::Cp8, "TOM/CP", 72, 48, 42, 30, 44, 46);
        filtered(hit, FltMode::Lp, 102, 0, 0, 0);
        laneVol = 58;
        break;
    }
    return;
  }

  // Lane 5: GHOST SNARE / HIGH CONGA / BREAK CHOP / CLICK
  laneVol = 52;
  switch (kit) {
    case DK::Hardgroove:
      setDrum(hit, DrumMachine::Tom8, "CONGA H", 76, 44, 0, 10, 30, 40);
      hit.transpose = static_cast<int8_t>(9 + (kv & 3));
      laneVol = 64;
      break;
    case DK::DnBLiquid:
    case DK::DnBHeavy:
    case DK::JungleBreak:
    case DK::GarageSwing:
      setDrum(hit, DrumMachine::Sd8, "GHOST SD", 64, clampi(24 + ds, 16, 34), 60, 74, 30, 36);
      hit.transpose = (kit == DK::JungleBreak) ? 3 : 1;
      filtered(hit, FltMode::Lp, 104, 0, 0, 0);
      laneVol = 56;
      break;
    case DK::IdmMicro:
      setDrum(hit, DrumMachine::Tom9, "ZAP", 64, 28, 72, 20, 88, 20);
      hit.transpose = 10;
      laneVol = 52;
      break;
    case DK::AmbientSoft:
      setDrum(hit, DrumMachine::Rs8, "WHISPER", 44, 34, 40, 30, 16, 0);
      hit.rsend = 50;
      laneVol = 40;
      break;
    default:
      setDrum(hit, (kv & 1) ? DrumMachine::Sd8 : DrumMachine::Cp8, "GHOST", 62, 26, 56, 66, 36, 38);
      filtered(hit, FltMode::Lp, 98, 0, 0, 0);
      laneVol = 50;
      break;
  }
}

// -----------------------------------------------------------------------------
// Rich, style-calibrated, seed-varied Tonal Voices
// -----------------------------------------------------------------------------
void electricKey(Instrument& patch, int tv, int shade, bool forceFm) {
  if (forceFm || tv == 0 || tv == 2) {
    instrSetType(patch, InstrType::Fm);
    fmSetMachine(patch, uint8_t(FmMachine::Tone));
    const bool warm = (tv == 0);
    patch.fmParam[3] = clampi((warm ? 95 : 86) + shade / 3, 72, 112);
    patch.fmParam[4] = warm ? 0 : 12;
    patch.fmParam[5] = clampi((warm ? 29 : 36) + shade / 3, 18, 52);
    patch.fmParam[6] = clampi((warm ? 21 : 28) + shade / 4, 12, 42);
    // Keep cutoff < 75 for Liquid DnB warmth contract
    filtered(patch, FltMode::Lp, clampi(69 + shade / 4, 58, 73), 2, 3, 52);
    envelope(patch, 38, 82, 54, 68);
    patch.send = 0;
    patch.rsend = 14;
    patch.vol = 88;
  } else if (tv == 1) {
    // Wavetable *SINSAW electric piano with gentle tremolo & auto-pan
    instrSetType(patch, InstrType::Synth);
    oscillator(patch, O::Wt, O::Tri, 30, 12, 66);
    setWt(patch, 0, "*SINSAW", clampi(18 + shade / 3, 8, 34));
    patch.macro[kMacSenv] = 86;
    patch.synEDec = 44;
    filtered(patch, FltMode::Lp, clampi(72 + shade / 3, 60, 84), 4, 6, 56);
    envelope(patch, 8, 92, 38, 68);
    lfo(patch, LfoDest::Vol, LfoWave::Sine, 6, 8);
    lfo2(patch, 0, LfoDest::Pan, LfoWave::Sine, 9, 16);
    patch.velCut = 10;
    patch.rsend = 18;
    patch.vol = 84;
  } else {
    // Warm tine / vibes blend
    instrSetType(patch, InstrType::Synth);
    oscillator(patch, O::Tri, O::Wt, 24, 12, 65);
    setWt(patch, 1, "*BELL", clampi(28 + shade / 3, 14, 48));
    patch.synRing = 10;
    filtered(patch, FltMode::Lp, clampi(74 + shade / 3, 62, 86), 2, 8, 54);
    envelope(patch, 6, 88, 30, 72);
    lfo(patch, LfoDest::Vol, LfoWave::Sine, 5, 9);
    patch.rsend = 22;
    patch.vol = 84;
  }
}

void softPulse(Instrument& patch, bool strings, int tv, int shade, bool forceSquarePwm) {
  if (forceSquarePwm || tv == 0 || tv == 1) {
    oscillator(patch, O::Square, (tv == 1 && !strings) ? O::Tri : O::Saw,
               strings ? 62 : 44, 0, clampi((strings ? 78 : 73) + shade / 4, 67, 84));
    patch.macro[kMacShp1] = clampi(52 + shade / 2, 30, 82);
    filtered(patch, (tv == 1) ? FltMode::Ladder : FltMode::Lp,
             clampi((strings ? 72 : 67) + shade / 3, 56, 82), 5, 6, 92);
    envelope(patch, strings ? 72 : 82, 100, 106, strings ? 88 : 96);
    lfo(patch, LfoDest::Dec, LfoWave::Sine, 9 + (tv & 1), 26);
    lfo2(patch, 0, LfoDest::Pan, LfoWave::Sine, 10 + (tv & 1), 22);
    patch.send = 0;
    patch.rsend = strings ? 26 : 36;
    patch.vol = strings ? 62 : 66;
  } else if (tv == 2) {
    // Evolving Wavetable *PWM + *SINSAW lush pad
    oscillator(patch, O::Wt, O::Wt, 48, 0, 72);
    setWt(patch, 0, "*PWM", 44);
    setWt(patch, 1, "*SINSAW", 36);
    filtered(patch, FltMode::Lp, clampi(68 + shade / 3, 56, 80), 6, 4, 96);
    envelope(patch, 84, 100, 108, 96);
    lfo(patch, LfoDest::Dec, LfoWave::Tri, 10, 22);
    lfo2(patch, 0, LfoDest::Pan, LfoWave::Sine, 11, 24);
    patch.rsend = 38;
    patch.vol = 60;
  } else {
    // Warm analog detuned string ensemble
    oscillator(patch, O::Saw, O::Saw, 60, 0, clampi(79 + shade / 4, 72, 86));
    filtered(patch, FltMode::Ladder, clampi(70 + shade / 3, 58, 82), 6, 8, 94);
    envelope(patch, 76, 98, 108, 92);
    lfo(patch, LfoDest::Fine, LfoWave::Sine, 6, 5);
    lfo2(patch, 0, LfoDest::Cutoff, LfoWave::Tri, 10, 14);
    patch.rsend = 32;
    patch.vol = 58;
  }
}

void shapeTone(Instrument& patch, TrackCfg& track, Tone kind, const Score& style,
               const StyleProfile& prof, int role, int tv, int shade) {
  instrSetType(patch, InstrType::Synth);
  const auto filt = FltMode::Lp;
  const int cs = shade / 2;  // cutoff shade ±8

  switch (kind) {
    case T::Sine: {
      const bool psy = prof.bass == BassStyle::RollingKbbb;
      const bool offbeat = prof.bass == BassStyle::OffbeatBounce;
      if (psy) {
        // Tight, punchy, phase-retriggered psytrance rolling bass
        oscillator(patch, O::Saw, tv == 1 ? O::Square : O::Tri, tv == 0 ? 18 : 28, 0);
        patch.synSub = tv == 2 ? 42 : 24;
        patch.synSubWave = uint8_t(SynSubWave::Sine);
        patch.synPhaseMode = uint8_t(SynPhaseMode::Retrig);
        filtered(patch, FltMode::Ladder, clampi(48 + cs / 2, 40, 58), clampi(18 + (tv & 1) * 8, 10, 32),
                 clampi(32 + cs / 2, 24, 42), 34);
        envelope(patch, 0, 44, 38, 14);
        patch.velCut = 10;
        patch.mono = true;
        patch.vol = 84;
        track.vol = style.style == S::DarkPsy ? 84 : 92;
      } else if (offbeat && tv >= 1) {
        // Snappy trance/rave offbeat pluck bass
        oscillator(patch, tv == 2 ? O::Square : O::Saw, O::Tri, 34, tv == 3 ? 12 : 0, 68);
        patch.synSub = 36;
        patch.synSubWave = uint8_t(SynSubWave::Sine);
        filtered(patch, FltMode::Ladder, clampi(52 + cs / 2, 44, 64), 16, 28, 42);
        envelope(patch, 2, 54, 48, 22);
        patch.mono = true;
        patch.vol = 84;
        track.vol = 94;
      } else if (tv == 1) {
        // Warm saturated 808/sub bass
        oscillator(patch, O::Tri, O::Sine, 28, 0);
        patch.synSub = 56;
        patch.synSubWave = uint8_t(SynSubWave::Sine);
        patch.synFold = 10;
        patch.synSatType = uint8_t(SynSatType::Light);
        patch.fmSat = 76;
        filtered(patch, filt, clampi(62 + cs / 2, 52, 72), 6, 6, 34);
        envelope(patch, 4, 62, 86, 22);
        patch.mono = true;
        patch.glide = (prof.bass == BassStyle::SubLock || prof.bass == BassStyle::FunkSync) ? 8 : 0;
        patch.vol = 90;
        track.vol = 94;
      } else if (tv == 2) {
        // Analog Moog-ish round bass
        oscillator(patch, O::Saw, O::Tri, 42, 0, 66);
        patch.synSub = 44;
        patch.synSubWave = uint8_t(SynSubWave::Sine);
        filtered(patch, FltMode::Ladder, clampi(50 + cs / 2, 42, 62), 14, 22, 42);
        envelope(patch, 4, 58, 72, 20);
        patch.keytrack = 20;
        patch.mono = true;
        patch.vol = 84;
        track.vol = 94;
      } else {
        // Clean deep Sine + Tri sub (original rebuild favourite, refined)
        oscillator(patch, O::Sine, O::Tri, 22, 12);
        patch.synSatType = uint8_t(SynSatType::Light);
        patch.fmSat = 72;
        filtered(patch, filt, clampi(66 + cs / 2, 56, 76), 7, 5, 28);
        envelope(patch, 6, 54, 88, 18);
        patch.mono = true;
        patch.vol = 94;
        track.vol = 94;
      }
      break;
    }
    case T::Acid:
      if (tv == 1) {
        // Hollow bubbly Square TB-303
        oscillator(patch, O::Square, O::Saw, 18, 0);
        patch.macro[kMacShp1] = clampi(24 + cs / 2, 16, 40);
        filtered(patch, FltMode::Ladder, clampi(46 + cs, 36, 62), clampi(84 + cs / 2, 72, 98), 52, 38);
      } else if (tv == 2) {
        // Gritty MS-20 acid squelch
        oscillator(patch, O::Saw, O::Square, 34, 0);
        filtered(patch, FltMode::Ms20, clampi(48 + cs, 38, 64), clampi(68 + cs / 2, 54, 82), 46, 44);
        patch.vol = 74;
      } else if (tv == 3) {
        // Liquid Wavetable *SAWSQR 303
        oscillator(patch, O::Wt, O::Saw, 24, 0);
        setWt(patch, 0, "*SAWSQR", clampi(32 + cs / 2, 18, 52));
        patch.macro[kMacSenv] = 94;
        patch.synEDec = 40;
        filtered(patch, FltMode::Ladder, clampi(46 + cs, 36, 60), clampi(80 + cs / 2, 68, 96), 50, 42);
      } else {
        // Classic juicy Saw TB-303
        oscillator(patch, O::Saw, O::Square, 12, 0);
        filtered(patch, FltMode::Ladder, clampi(44 + cs, 34, 60), clampi(82 + cs / 2, 70, 96), 50, 40);
      }
      envelope(patch, 2, 42, 72, 22);
      patch.mono = true;
      patch.synAcid = true;
      patch.velCut = 22;
      patch.glide = 16;
      break;

    case T::Reese:
      if (tv == 1) {
        // Neuro sync-growl Reese
        oscillator(patch, O::Saw, O::Saw, 62, 7, 72);
        patch.synSync = true;
        patch.synFold = 24;
        patch.synSub = 36;
        filtered(patch, FltMode::Ladder, clampi(68 + cs, 56, 80), 30, 16, 48);
        lfo(patch, LfoDest::Cutoff, LfoWave::Tri, 4, 22);
        lfo2(patch, 0, LfoDest::Fold, LfoWave::Sine, 7, 16);
        patch.vol = 76;
      } else if (tv == 2) {
        // Wavetable *SAWSQR Reese
        oscillator(patch, O::Wt, O::Saw, 56, 0, 78);
        setWt(patch, 0, "*SAWSQR", 46);
        filtered(patch, FltMode::Ladder, clampi(70 + cs, 58, 82), 24, 18, 48);
        lfo(patch, LfoDest::Cutoff, LfoWave::Sine, 6, 20);
        lfo2(patch, 0, LfoDest::Dec, LfoWave::Tri, 8, 20);
        patch.vol = 84;
      } else if (tv == 3) {
        // Dark MS-20 Reese
        oscillator(patch, O::Saw, O::Square, 52, 0, 79);
        patch.synSub = 36;
        filtered(patch, FltMode::Ms20, clampi(64 + cs, 54, 76), 34, 16, 46);
        lfo(patch, LfoDest::Cutoff, LfoWave::Tri, 5, 20);
        patch.vol = 74;
      } else {
        // Classic detuned Saw Reese
        oscillator(patch, O::Saw, O::Saw, 56, 0, clampi(81 + shade / 4, 74, 88));
        filtered(patch, filt, clampi(72 + cs, 60, 84), 24, 19, 46);
        lfo(patch, LfoDest::Cutoff, LfoWave::Tri, 4, 22);
        patch.vol = 88;
      }
      envelope(patch, 7, 50, 84, 24);
      patch.mono = true;
      break;

    case T::Growl: {
      const bool ukBass = (style.style == S::UkBassline);
      const bool raveInd =
          (style.style == S::Gabber || style.style == S::ElectroIndustrial ||
           style.style == S::IndustrialHardcore || style.style == S::IndustrialTechno ||
           style.style == S::OldSkoolRave || style.style == S::RaveTechno);
      if (ukBass) {
        if (tv == 0 || tv == 2) {
          // Authentic UK Bassline FM donk / warp bass
          instrSetType(patch, InstrType::Fm);
          fmSetMachine(patch, uint8_t(FmMachine::Tone));
          patch.fmParam[1] = (tv == 0) ? 24 : 17;  // 2:1 or 1.5:1 ratio
          patch.fmParam[2] = 56;                    // crisp attack punch
          patch.fmParam[3] = clampi(72 + shade / 3, 58, 86);
          patch.fmParam[4] = clampi(62 + shade / 2, 44, 80);
          patch.fmParam[5] = clampi(76 + shade / 2, 60, 92);
          patch.fmParam[6] = clampi(72 + shade / 2, 54, 88);
          filtered(patch, FltMode::Ladder, clampi(64 + cs, 52, 78), 24, 26, 44);
          lfo(patch, LfoDest::Cutoff, LfoWave::Sine, 4, 22);
          patch.vol = 86;
        } else {
          // Punchy resonant sync/fold UK warp bass
          oscillator(patch, O::Saw, O::Square, 48, 0, 68);
          patch.synSync = (tv == 1);
          patch.synSub = 48;
          patch.synSubWave = uint8_t(SynSubWave::Sine);
          patch.synFold = 18;
          filtered(patch, FltMode::Ladder, clampi(58 + cs, 46, 72), 34, 34, 42);
          lfo(patch, LfoDest::Cutoff, LfoWave::Tri, 4, 24);
          patch.vol = 82;
        }
        envelope(patch, 4, 48, 76, 22);
        patch.glide = 10;
      } else if (raveInd) {
        if (tv == 1) {
          // Aggressive MS-20 ring-mod industrial riff
          oscillator(patch, O::Saw, O::Square, 52, 7, 70);
          patch.synRing = 30;
          patch.synFold = 22;
          filtered(patch, FltMode::Ms20, clampi(64 + cs, 52, 76), 36, 28, 46);
          lfo(patch, LfoDest::Cutoff, LfoWave::Tri, 4, 22);
          patch.vol = 74;
        } else if (tv == 2) {
          // Hard-sync wavetable rave/industrial lead
          oscillator(patch, O::Wt, O::Saw, 48, 12, 72);
          setWt(patch, 0, "*SYNC", 42);
          patch.macro[kMacSenv] = 102;
          patch.synEDec = 42;
          filtered(patch, FltMode::Ladder, clampi(68 + cs, 56, 80), 28, 24, 48);
          lfo(patch, LfoDest::Dec, LfoWave::Tri, 4, 24);
          patch.vol = 78;
        } else {
          // Classic detuned Hoover / rave synth riff
          oscillator(patch, O::HyperSaw, O::Saw, 0, 0, clampi(84 + shade / 4, 76, 92));
          patch.macro[kMacShp1] = clampi(72 + cs / 2, 56, 88);
          patch.synSub = 32;
          filtered(patch, FltMode::Ladder, clampi(70 + cs, 58, 82), 24, 22, 48);
          lfo(patch, LfoDest::Fine, LfoWave::Tri, 5, 14);
          patch.vol = 72;
        }
        envelope(patch, 6, 52, 78, 26);
      } else if (tv == 0) {
        // FM Neuro / Jump-Up growl bass
        instrSetType(patch, InstrType::Fm);
        fmSetMachine(patch, uint8_t(FmMachine::Tone));
        patch.fmParam[1] = 24;  // 2:1 clean bass harmonic ratio
        patch.fmParam[2] = 48;  // punchy transient
        patch.fmParam[3] = clampi(74 + shade / 3, 60, 88);
        patch.fmParam[4] = clampi(76 + shade / 2, 58, 92);
        patch.fmParam[5] = clampi(82 + shade / 2, 66, 96);
        patch.fmParam[6] = clampi(72 + shade / 2, 54, 88);
        filtered(patch, FltMode::Ladder, clampi(68 + cs, 56, 80), 26, 26, 44);
        envelope(patch, 5, 48, 76, 22);
        lfo(patch, LfoDest::Cutoff, LfoWave::Sine, 4, 24);
        patch.vol = 84;
      } else if (tv == 1) {
        // Hard-sync MS-20 tearing warp
        oscillator(patch, O::Saw, O::Saw, 52, 12, 68);
        patch.synSync = true;
        patch.synFold = 24;
        patch.synSub = 36;
        filtered(patch, FltMode::Ms20, clampi(60 + cs, 48, 72), 34, 28, 44);
        envelope(patch, 6, 48, 76, 24);
        lfo(patch, LfoDest::Cutoff, LfoWave::Tri, 4, 24);
        patch.vol = 74;
      } else if (tv == 2) {
        // Wavetable *SYNC resonant mid-bass
        oscillator(patch, O::Wt, O::Square, 44, 12, 68);
        setWt(patch, 0, "*SYNC", 40);
        patch.macro[kMacSenv] = 96;
        patch.synEDec = 44;
        filtered(patch, FltMode::Ladder, clampi(66 + cs, 54, 78), 28, 24, 44);
        envelope(patch, 6, 48, 76, 24);
        lfo(patch, LfoDest::Dec, LfoWave::Tri, 3, 28);
        patch.vol = 82;
      } else {
        // Bandpass ring-mod neuro mid-bass
        oscillator(patch, O::Saw, O::Square, 48, 7, 68);
        patch.synRing = 28;
        patch.synSub = 34;
        filtered(patch, FltMode::Bp, clampi(66 + cs, 54, 78), 28, 22, 44);
        envelope(patch, 6, 48, 76, 24);
        lfo(patch, LfoDest::Cutoff, LfoWave::Sine, 4, 26);
        patch.vol = 82;
      }
      patch.mono = true;
      patch.rsend = style.style == S::DarkPsy ? 19 : 8;
      break;
    }

    case T::Stab:
      if (tv == 1) {
        oscillator(patch, O::Saw, O::Square, 54, 7, 70);
        filtered(patch, FltMode::Ladder, clampi(64 + cs, 54, 78), 20, 26, 48);
        envelope(patch, 12, 62, 34, 56);
      } else if (tv == 2) {
        oscillator(patch, O::Wt, O::Tri, 44, 0, 72);
        setWt(patch, 0, "*SAWSQR", 50);
        filtered(patch, filt, clampi(70 + cs, 58, 82), 14, 18, 56);
        envelope(patch, 20, 62, 42, 62);
      } else {
        oscillator(patch, O::Saw, O::Tri, 52, 0, 69);
        filtered(patch, filt, clampi(69 + cs, 58, 82), 12, 14, 60);
        envelope(patch, 28, 63, 46, 66);
      }
      patch.rsend = 12;
      break;

    case T::Pad:
      if (tv == 1) {
        oscillator(patch, O::Wt, O::Tri, 44, 0, 72);
        setWt(patch, 0, "*PWM", 44);
        filtered(patch, filt, clampi(66 + cs, 54, 78), 12, 4, 76);
        lfo(patch, LfoDest::Dec, LfoWave::Sine, 10, 18);
      } else if (tv == 2) {
        oscillator(patch, O::Saw, O::Tri, 36, 12, 74);
        filtered(patch, FltMode::Ladder, clampi(60 + cs, 50, 72), 14, 6, 80);
        lfo(patch, LfoDest::Cutoff, LfoWave::Tri, 10, 15);
      } else {
        oscillator(patch, O::Tri, O::Saw, 24, 0, 71);
        filtered(patch, filt, clampi(62 + cs, 52, 74), 16, 5, 72);
        lfo(patch, LfoDest::Cutoff, LfoWave::Sine, 10, 17);
      }
      envelope(patch, 58, 96, 90, 78);
      patch.send = 19;
      patch.rsend = 54;
      patch.vol = 82;
      break;

    case T::Bell:
      if (tv == 1) {
        instrSetType(patch, InstrType::Synth);
        oscillator(patch, O::Wt, O::Tri, 38, 12, 66);
        setWt(patch, 0, "*BELL", clampi(34 + cs, 16, 62));
        filtered(patch, filt, clampi(84 + cs, 70, 98), 4, 0, 56);
        envelope(patch, 10, 78, 22, 68);
        patch.rsend = 26;
        patch.vol = 74;
      } else if (tv == 2) {
        instrSetType(patch, InstrType::Fm);
        fmSetMachine(patch, uint8_t(FmMachine::Toy));
        patch.fmParam[3] = 84;
        patch.fmParam[5] = clampi(48 + cs, 28, 72);
        patch.fmParam[6] = 36;
        filtered(patch, filt, clampi(80 + cs, 66, 94), 6, 0, 56);
        envelope(patch, 14, 76, 26, 64);
        patch.rsend = 24;
        patch.vol = 70;
      } else {
        instrSetType(patch, InstrType::Fm);
        fmSetMachine(patch, uint8_t(FmMachine::Tone));
        patch.fmParam[3] = 92;
        patch.fmParam[5] = clampi(43 + cs / 2, 28, 62);
        patch.fmParam[6] = 19;
        filtered(patch, filt, clampi(79 + cs, 66, 92), 7, 0, 61);
        envelope(patch, 24, 80, 36, 70);
        patch.rsend = 22;
        patch.vol = 75;
      }
      break;

    case T::Glass:
      instrSetType(patch, InstrType::String);
      patch.machine = uint8_t(StringModel::Modal);
      patch.macro[kMacDamp] = clampi(58 + (tv - 1) * 7 + cs / 2, 34, 84);
      patch.macro[kMacBright] = clampi(32 + (tv & 1) * 14 + cs / 2, 18, 68);
      patch.macro[kMacStruct] = clampi(76 + (tv - 1) * 9, 44, 108);
      patch.macro[kMacPos] = clampi(48 + tv * 8, 26, 84);
      patch.macro[kMacExc] = clampi(88 - tv * 10, 46, 100);
      filtered(patch, filt, clampi(84 + cs, 70, 98), 5, 0, 48);
      patch.rsend = 18;
      patch.vol = 66;
      break;

    case T::Chirp:
      instrSetType(patch, InstrType::Fm);
      fmSetMachine(patch, (tv == 2) ? uint8_t(FmMachine::Toy) : uint8_t(FmMachine::Tone));
      patch.fmParam[3] = clampi(72 + cs / 2, 54, 92);
      patch.fmParam[5] = clampi(58 + (tv & 1) * 12 + cs / 2, 40, 88);
      patch.fmParam[6] = clampi(48 + cs / 2, 30, 74);
      filtered(patch, FltMode::Bp, clampi(80 + cs, 66, 96), 8 + (tv & 1) * 8, -6, 60);
      envelope(patch, 28, 62, 50, 52);
      patch.rsend = 10;
      patch.vol = 68;
      break;

    case T::Bright:
      if (tv == 1) {
        // Wide HyperSaw lead
        oscillator(patch, O::HyperSaw, O::Saw, 0, 0, clampi(74 + cs / 3, 66, 84));
        patch.macro[kMacShp1] = clampi(62 + cs / 2, 44, 82);
        filtered(patch, filt, clampi(78 + cs, 66, 90), 8, 12, 60);
        envelope(patch, 24, 58, 92, 54);
        patch.vol = 74;
      } else if (tv == 2) {
        // Melodic Wavetable *SINSAW lead
        oscillator(patch, O::Wt, O::Saw, 44, 0, 72);
        setWt(patch, 0, "*SINSAW", 48);
        patch.macro[kMacSenv] = 84;
        patch.synEDec = 60;
        filtered(patch, FltMode::Ladder, clampi(76 + cs, 64, 88), 12, 12, 60);
        envelope(patch, 22, 60, 92, 54);
        patch.vol = 80;
      } else {
        oscillator(patch, O::Saw, O::Square, 50, 0, clampi(75 + shade / 4, 68, 82));
        patch.macro[kMacShp2] = 42;
        filtered(patch, filt, clampi(76 + cs, 64, 88), 9, 10, 63);
        envelope(patch, 28, 58, 94, 54);
        lfo(patch, LfoDest::Fine, LfoWave::Sine, 4, 4);
      }
      patch.rsend = 14;
      break;

    case T::Organ:
      if (tv == 1 || tv == 2) {
        oscillator(patch, O::Wt, O::Tri, 26, 12, 66);
        setWt(patch, 0, "*ORGAN", clampi(56 + tv * 12, 36, 92));
        filtered(patch, filt, clampi(80 + cs, 68, 92), 12, 8, 42);
      } else {
        oscillator(patch, O::Square, O::Sine, 47, 12);
        filtered(patch, filt, clampi(79 + cs, 68, 92), 16, 9, 39);
      }
      envelope(patch, 10, 48, 70, 32);
      patch.send = 16;
      patch.rsend = 20;
      break;

    case T::Noise:
      oscillator(patch, O::Tri, O::Tri, 21, 7, 73);
      filtered(patch, FltMode::Bp, clampi(73 + cs, 60, 88), 14, -8, 77);
      envelope(patch, 58, 70, 84, 84);
      patch.synNoise = clampi(66 + cs / 2, 48, 84);
      patch.rsend = 22;
      lfo(patch, LfoDest::Cutoff, LfoWave::Tri, 10, 14);
      break;

    case T::DubChord:
      if (tv == 1) {
        oscillator(patch, O::Wt, O::Saw, 44, 0, 72);
        setWt(patch, 0, "*PWM", 48);
        filtered(patch, FltMode::Ladder, clampi(66 + cs, 54, 78), 14, 16, 62);
        envelope(patch, 38, 66, 58, 74);
        lfo(patch, LfoDest::Dec, LfoWave::Sine, 10, 16);
      } else if (tv == 2) {
        oscillator(patch, O::Saw, O::Tri, 42, 0, 71);
        filtered(patch, FltMode::Ms20, clampi(64 + cs, 54, 76), 18, 12, 64);
        envelope(patch, 42, 66, 60, 76);
        patch.vol = 74;
      } else {
        oscillator(patch, O::Saw, O::Square, 38, 0, 70);
        patch.macro[kMacShp2] = 52;
        filtered(patch, filt, clampi(70 + cs, 58, 82), 9, 10, 68);
        envelope(patch, 46, 65, 66, 78);
        lfo(patch, LfoDest::Col, LfoWave::Sine, 10, 14);
      }
      patch.send = 0;  // Dub chord delay is gated per-step via Fx::DLY
      patch.rsend = 12;
      if (patch.vol == 100) patch.vol = 80;
      break;

    case T::PwmPad:
    case T::StringPad: {
      const bool forceSquare = (style.style == S::LiquidDnb && role == 5);
      softPulse(patch, kind == T::StringPad, tv, shade, forceSquare);
      break;
    }

    case T::Swell:
      if (tv == 1) {
        oscillator(patch, O::Wt, O::Tri, 40, 7, 74);
        setWt(patch, 0, "*BELL", 30);
        patch.synNoise = 18;
      } else {
        oscillator(patch, O::Tri, O::Saw, 32, 7, 74);
        patch.synNoise = 24;
      }
      filtered(patch, filt, clampi(66 + cs, 54, 78), 6, 2, 97);
      envelope(patch, 88, 97, 94, 104);
      lfo(patch, LfoDest::Pan, LfoWave::Sine, 11, 24);
      patch.rsend = 44;
      patch.vol = 66;
      break;

    case T::Drone:
      oscillator(patch, O::Tri, (tv & 1) ? O::Saw : O::Square, 34, -5, 72);
      patch.synRing = clampi(18 + (tv & 1) * 10, 10, 34);
      patch.synNoise = clampi(44 + cs / 2, 24, 62);
      filtered(patch, (tv == 2) ? FltMode::Ladder : filt, clampi(60 + cs, 48, 72), 12, 0, 97);
      envelope(patch, 82, 103, 108, 98);
      lfo(patch, LfoDest::Cutoff, LfoWave::Sine, 11, 15);
      patch.rsend = 22;
      patch.vol = 64;
      break;

    case T::SoftKey: {
      const bool forceFm = (style.style == S::LiquidDnb && role == 2);
      electricKey(patch, tv, shade, forceFm);
      break;
    }

    case T::GarageOrgan:
      if (tv == 0 || tv == 2) {
        oscillator(patch, O::Wt, O::Tri, 26, 12, 66);
        setWt(patch, 0, "*ORGAN", tv == 0 ? 74 : 52);
        filtered(patch, filt, clampi(80 + cs, 68, 94), 8, 12, 54);
        envelope(patch, 14, 54, 88, 56);
        patch.vol = 80;
      } else {
        oscillator(patch, O::Square, O::Sine, 56, 12);
        patch.macro[kMacShp1] = 47;
        filtered(patch, filt, clampi(76 + cs, 64, 88), 7, 6, 60);
        envelope(patch, 24, 52, 96, 62);
        patch.vol = 85;
      }
      patch.rsend = 10;
      break;

    case T::Reed:
      if (tv == 1) {
        oscillator(patch, O::Wt, O::Tri, 44, 0, 68);
        setWt(patch, 0, "*TRISQR", 48);
        filtered(patch, FltMode::Ladder, clampi(68 + cs, 56, 80), 14, 14, 54);
      } else {
        oscillator(patch, O::Square, O::Tri, 50, 0, 67);
        patch.macro[kMacShp1] = clampi(48 + cs / 2, 32, 68);
        filtered(patch, filt, clampi(68 + cs, 56, 80), 13, 11, 59);
      }
      envelope(patch, 38, 57, 88, 58);
      lfo(patch, LfoDest::Dec, LfoWave::Sine, 9, 15);
      break;

    case T::Pluck:
      if (tv == 2) {
        // Synth wavetable pluck
        oscillator(patch, O::Wt, O::Square, 42, 0, 67);
        setWt(patch, 0, "*SAWSQR", 44);
        patch.macro[kMacSenv] = 104;
        patch.synEDec = 32;
        filtered(patch, FltMode::Ladder, clampi(62 + cs, 50, 76), 18, 30, 42);
        envelope(patch, 2, 58, 12, 48);
        patch.vol = 76;
      } else {
        instrSetType(patch, InstrType::String);
        patch.machine = uint8_t(StringModel::String);
        patch.macro[kMacDamp] = clampi(58 + (tv - 1) * 8 + cs / 2, 38, 82);
        patch.macro[kMacBright] = clampi(28 + (tv & 1) * 12 + cs / 2, 16, 56);
        patch.macro[kMacStruct] = 12;
        patch.macro[kMacPos] = clampi(80 - tv * 8, 48, 92);
        patch.macro[kMacExc] = 32;
        filtered(patch, filt, clampi(82 + cs, 68, 96), 0, 0, 40);
        patch.vol = 68;
      }
      patch.rsend = 12;
      break;

    case T::RaveStab:
      if (tv == 1) {
        oscillator(patch, O::HyperSaw, O::Saw, 0, 0, 76);
        patch.macro[kMacShp1] = 68;
        filtered(patch, filt, clampi(80 + cs, 68, 92), 10, 18, 50);
        envelope(patch, 14, 58, 72, 54);
        patch.vol = 68;
      } else if (tv == 2) {
        oscillator(patch, O::Square, O::Saw, 56, 12, 74);
        patch.synRing = 14;
        filtered(patch, FltMode::Ladder, clampi(78 + cs, 66, 90), 14, 18, 52);
        envelope(patch, 18, 60, 78, 56);
        patch.vol = 74;
      } else {
        oscillator(patch, O::Saw, O::Saw, 64, 12, 78);
        filtered(patch, filt, clampi(84 + cs, 72, 94), 8, 10, 56);
        envelope(patch, 26, 59, 88, 60);
        patch.vol = 76;
      }
      patch.rsend = 14;
      break;

    case T::PsySweep:
      if (tv == 1) {
        oscillator(patch, O::Wt, O::Square, 48, 7, 68);
        setWt(patch, 0, "*SYNC", 38);
        patch.macro[kMacSenv] = 96;
        patch.synEDec = 52;
        filtered(patch, FltMode::Ms20, clampi(60 + cs, 48, 74), 38, 24, 58);
        patch.vol = 74;
      } else if (tv == 2) {
        instrSetType(patch, InstrType::Fm);
        fmSetMachine(patch, uint8_t(FmMachine::Tone));
        patch.fmParam[1] = 40;  // 3:1 psychedelic FM lead sweep
        patch.fmParam[3] = 86;
        patch.fmParam[4] = 52;
        patch.fmParam[5] = 74;
        patch.fmParam[6] = 68;
        filtered(patch, FltMode::Bp, clampi(64 + cs, 52, 78), 26, 22, 60);
        patch.vol = 82;
      } else {
        oscillator(patch, O::Saw, O::Square, 50, 7, 68);
        patch.synSync = true;
        filtered(patch, FltMode::Bp, clampi(62 + cs, 50, 76), 34, 22, 62);
        patch.vol = 80;
      }
      envelope(patch, 32, 63, 86, 64);
      patch.fAtk = 30;
      lfo(patch, LfoDest::Cutoff, LfoWave::Tri, 5, 22);
      patch.mono = true;
      break;

    case T::TranceLead:
      if (tv == 0 || tv == 2) {
        // Lush HyperSaw trance supersaw
        oscillator(patch, O::HyperSaw, O::Saw, 0, 0, clampi(78 + shade / 4, 70, 86));
        patch.macro[kMacShp1] = clampi(66 + cs / 2, 48, 84);
        filtered(patch, filt, clampi(80 + cs, 68, 94), 8, 12, 62);
        envelope(patch, 28, 62, 94, 66);
        lfo(patch, LfoDest::Fine, LfoWave::Sine, 6, 4);
        patch.vol = 72;
      } else if (tv == 1) {
        oscillator(patch, O::Saw, O::Saw, 58, 0, clampi(82 + shade / 4, 74, 88));
        filtered(patch, FltMode::Ladder, clampi(78 + cs, 66, 92), 10, 12, 64);
        envelope(patch, 34, 62, 96, 68);
        lfo(patch, LfoDest::Fine, LfoWave::Sine, 7, 5);
        patch.vol = 80;
      } else {
        oscillator(patch, O::Wt, O::Saw, 52, 0, 78);
        setWt(patch, 0, "*PWM", 48);
        filtered(patch, filt, clampi(82 + cs, 70, 94), 10, 10, 62);
        envelope(patch, 28, 62, 94, 66);
        lfo(patch, LfoDest::Dec, LfoWave::Sine, 7, 16);
        patch.vol = 78;
      }
      patch.rsend = 18;
      break;
  }
}

}  // namespace

const char* toneName(Tone tone) {
  static constexpr const char* toneNames[] = {
      "SUB",      "ACID",     "REESE",   "GROWL",    "STAB",     "PAD",      "BELL",     "GLASS",
      "METAL",    "LEAD",     "ORGAN",   "NOISE",    "DUB POLY", "PWM PAD",  "STR PAD",  "SWELL",
      "DRONE",    "SOFTKEY",  "G ORGAN", "REED",     "PLUCK",    "RAVESTAB", "PSY CALL", "TRN LEAD"};
  static_assert(sizeof(toneNames) / sizeof(*toneNames) == static_cast<int>(T::TranceLead) + 1);
  return toneNames[static_cast<int>(tone)];
}

bool isBed(Tone tone) {
  return tone == T::Pad || tone == T::PwmPad || tone == T::StringPad ||
         tone == T::Drone || tone == T::Swell || tone == T::Noise;
}

int kitSize(const Score&) { return kDiceKitLanes; }

void createKit(Instrument& kit, Instrument* instruments, const int8_t* slots, int slotCount,
               const Score& style, const Composition& plan) {
  kit = Instrument();
  instrSetType(kit, InstrType::Kit);
  named(kit, "DICE KIT");
  const auto& prof = styleProfile(style.style);
  const int count = std::min(slotCount, kDiceKitLanes);
  const int kv = plan.variety ? plan.timbreVar[0] : 0;
  const int shade = plan.variety ? plan.timbreShade[0] : 0;
  for (int lane = 0; lane < count; ++lane) {
    if (slots[lane] < 0 || slots[lane] >= kInstruments) continue;
    auto& patch = instruments[slots[lane]];
    patch = Instrument();
    uint8_t laneVol = 100;
    buildKitLane(patch, laneVol, style, prof, lane, kv, shade);
    kit.kit[lane].instr = static_cast<uint8_t>(slots[lane]);
    kit.kit[lane].vol = laneVol;
  }
}

void createVoice(Instrument& instrument, TrackCfg& track, const Score& style, int role,
                 const Composition& plan) {
  instrument = Instrument();
  const auto& prof = styleProfile(style.style);
  const auto tone = plan.variety ? plan.voiceTone[role - 1] : style.voices[role - 1].tone;
  const int tv = plan.variety ? plan.timbreVar[role] : 0;
  const int shade = plan.variety ? plan.timbreShade[role] : 0;

  shapeTone(instrument, track, tone, style, prof, role, tv, shade);
  named(instrument, toneName(tone));

  // Track-level space & character mood (0=balanced, 1=dry/club, 2=spacious/dubby, 3=gritty/driven)
  if (plan.variety && role >= 2 && style.style != S::DubTechno) {
    if (plan.spaceMood == 1) {
      instrument.rsend = static_cast<uint8_t>(instrument.rsend / 2);
      instrument.send = static_cast<uint8_t>(instrument.send / 2);
      instrument.release = static_cast<uint8_t>(clampi(int(instrument.release) - 10, 10, 120));
    } else if (plan.spaceMood == 2) {
      if (!(style.style == S::LiquidDnb && role == 2))
        instrument.send = static_cast<uint8_t>(clampi(int(instrument.send) + 18, 0, 56));
      instrument.rsend = static_cast<uint8_t>(clampi(int(instrument.rsend) + 16, 0, 72));
    } else if (plan.spaceMood == 3 && !isBed(tone)) {
      if (role == plan.leadRole || role == 1) {
        track.drive = static_cast<uint8_t>(clampi(int(track.drive) + 16, 0, 32));
        track.driveModel = uint8_t(DriveModel::Tanh);
      }
    }
  }

  constexpr uint8_t volumes[] = {100, 98, 100, 80, 68, 60};
  constexpr uint8_t pan[] = {64, 64, 58, 80, 42, 78};
  if (tone != T::Sine) track.vol = volumes[role];
  track.pan = (tone == T::Sine || role == 1) ? 64 : pan[role];

  // Stereo flip on alternating takes for fresh spatial image
  if (plan.variety && role >= 2 && (plan.variant & 1) && style.style != S::DubTechno)
    track.pan = static_cast<uint8_t>(128 - track.pan);

  // Style-specific mix & voice refinements
  if (style.style == S::DubTechno && role > 1) {
    constexpr uint8_t dubVolume[] = {112, 88, 88, 70};
    constexpr uint8_t dubPan[] = {62, 92, 33, 75};
    constexpr int8_t dubFine[] = {0, -4, 4, 0};
    track.vol = dubVolume[role - 2];
    track.pan = dubPan[role - 2];
    instrument.fine = dubFine[role - 2];
  }
  if (style.pulse == P::Drone && style.style != S::ClicksCuts && role >= 1) {
    track.vol = static_cast<uint8_t>(clampi(int(track.vol) + 18, 40, 118));
    instrument.vol = static_cast<uint8_t>(clampi(int(instrument.vol) + 14, 40, 110));
  }
  if (style.style == S::DarkPsy && role >= 3) {
    constexpr uint8_t psyVolume[] = {90, 74, 60};
    track.vol = psyVolume[role - 3];
  }
  if (style.style == S::LiquidDnb && role == 3) track.pan = 49;
  if (style.style == S::LiquidDnb && role == 5) {
    track.vol = 52;
    track.pan = 84;
  }
  if (style.style == S::JumpUp && role == 2) {
    track.vol = 104;
    track.pan = 64;
  }
  if (style.style == S::SpeedGarage && role == 1) instrument.glide = 24;
  if ((style.style == S::IndustrialHardcore || style.style == S::ElectroIndustrial) && role == 1) {
    track.drive = 28;
    track.driveModel = uint8_t(DriveModel::Asym);
  }
  if (style.style == S::Darkwave && role == 2) {
    instrument.macro[kMacDet] = 79;
    lfo(instrument, LfoDest::Pan, LfoWave::Sine, 7, 25);
  }
  if (style.style == S::BleepBass && role == 2) {
    instrSetType(instrument, InstrType::Synth);
    oscillator(instrument, O::Sine, O::Tri, 12, 12);
    envelope(instrument, 6, 36, 62, 22);
    filtered(instrument, FltMode::Lp, clampi(96 + shade / 2, 84, 108), 18, 14, 34);
    instrument.send = 28;
    instrument.rsend = 14;
  }

  // Gentle sidechain pump from T1 DRUMS onto pads/beds in 4/4 club styles
  if (prof.sidechain && role >= 3 && isBed(tone)) {
    track.folSrc = 1;  // Track 1 (DRUMS)
    track.folDest = uint8_t(LfoDest::Vol);
    track.folAmt = -24;
    track.folAtk = 4;
    track.folRel = 42;
  }
}

}  // namespace mt::dice_detail
