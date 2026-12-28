#include "os_overlay.h"
#include "ui/theme.h"
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace brickos {
namespace {
constexpr const char* kCfgPath = "/userdata/settings/brick-os.cfg";

// Convert 16-bit linear peak (0..32767) into perceptual dB meter fraction (0..1 over -42..0 dB).
float peakToMeter(int peak) {
  if (peak <= 20) return 0.f;
  const float norm = std::min(1.f, static_cast<float>(peak) / 32767.f);
  const float db = 20.f * std::log10(norm);
  return std::clamp((db + 42.f) / 42.f, 0.f, 1.f);
}
}  // namespace

const char* OsOverlay::fnActionShortName(FnAction a) {
  switch (a) {
    case FnAction::Mute: return "MUTE";
    case FnAction::PerfLatch: return "PERF";
    case FnAction::LedOff: return "LED OFF";
    case FnAction::DimScreen: return "DIM";
    case FnAction::ShiftLock: return "SHIFT";
  }
  return "MUTE";
}

const char* OsOverlay::usbModeShortName(UsbMode m) {
  switch (m) {
    case UsbMode::Host: return "HOST";
    case UsbMode::Drive: return "USB DRIVE";
    case UsbMode::AudioMidi: return "USB AUDIO";
  }
  return "HOST";
}

const char* OsOverlay::ledModeShortName(LedMode m) {
  switch (m) {
    case LedMode::Beat: return "BEAT";
    case LedMode::Static: return "STATIC";
    case LedMode::Off: return "OFF";
  }
  return "BEAT";
}

const char* OsOverlay::ledColorShortName(LedColor c) {
  switch (c) {
    case LedColor::Cyan: return "CYAN";
    case LedColor::Theme: return "THEME";
    case LedColor::Blue: return "BLUE";
    case LedColor::Purple: return "PURPLE";
    case LedColor::Magenta: return "MAGENTA";
    case LedColor::Red: return "RED";
    case LedColor::Orange: return "ORANGE";
    case LedColor::Amber: return "AMBER";
    case LedColor::Green: return "GREEN";
    case LedColor::White: return "WHITE";
    default: return "CYAN";
  }
}

const char* OsOverlay::bottomViewShortName(BottomView v) {
  switch (v) {
    case BottomView::Full: return "FULL";
    case BottomView::Scope: return "SCOPE+VU";
    case BottomView::Steps: return "STEPS+VU";
    default: return "FULL";
  }
}

void OsOverlay::loadConfig() {
  bool wantWifi = false;
  {
    std::ifstream f(kCfgPath);
    if (!f) return;
    std::string line;
    while (std::getline(f, line)) {
      const auto eq = line.find('=');
      if (eq == std::string::npos) continue;
      const std::string k = line.substr(0, eq);
      const int v = std::atoi(line.substr(eq + 1).c_str());
      if (k == "volume_spk") audio_.setSpeakerVolumePct(v);
      else if (k == "volume_hp") audio_.setHeadphoneVolumePct(v);
      else if (k == "volume") {
        audio_.setSpeakerVolumePct(v);
        audio_.setHeadphoneVolumePct(v);
      } else if (k == "brightness") hw_.setBrightness(v);
      else if (k == "led_mode" && v >= 0 && v <= 2) hw_.setLedMode(static_cast<LedMode>(v));
      else if (k == "led_color" && v >= 0 && v < static_cast<int>(LedColor::Count))
        hw_.setLedColor(static_cast<LedColor>(v));
      else if ((k == "bottom_view" || k == "top_view") && v >= 0 && v < static_cast<int>(BottomView::Count))
        bottomView_ = static_cast<BottomView>(v);
      else if (k == "fn_action" && v >= 0 && v <= 4) fnAction_ = static_cast<FnAction>(v);
      else if (k == "wifi" && v == 1) wantWifi = true;
    }
  }  // Close brick-os.cfg BEFORE spawning wpa_supplicant/udhcpc so child daemons don't hold /userdata open!
  if (wantWifi) hw_.setWifiEnabled(true);
}

void OsOverlay::saveConfig() const {
  std::ofstream f(kCfgPath, std::ios::trunc);
  if (!f) return;
  f << "volume_spk=" << audio_.speakerVolumePct() << "\n";
  f << "volume_hp=" << audio_.headphoneVolumePct() << "\n";
  f << "brightness=" << hw_.brightness() << "\n";
  f << "led_mode=" << static_cast<int>(hw_.ledMode()) << "\n";
  f << "led_color=" << static_cast<int>(hw_.ledColor()) << "\n";
  f << "bottom_view=" << static_cast<int>(bottomView_) << "\n";
  f << "fn_action=" << static_cast<int>(fnAction_) << "\n";
  f << "wifi=" << (hw_.wifiEnabled() ? 1 : 0) << "\n";
}

bool OsOverlay::enterUsbDriveMode(std::string* errOut) {
  audio_.setUsbAudioEnabled(false);
  saveConfig();
  if (hw_.setUsbMode(UsbMode::Drive, errOut)) {
    usbDriveModal_ = true;
    return true;
  }
  return false;
}

void OsOverlay::exitUsbDriveMode() {
  if (!usbDriveModal_) return;
  hw_.setUsbMode(UsbMode::Host);
  usbDriveModal_ = false;
}

bool OsOverlay::handleButton(brick::Button b, bool down) {
  if (!usbDriveModal_) return false;
  if (down && (b == brick::Button::B || b == brick::Button::A)) {
    exitUsbDriveMode();
  }
  return true;
}

bool OsOverlay::updateVis(const BottomPanelState& st) {
  if (usbDriveModal_) return false;
  const uint32_t now = SDL_GetTicks();
  if (now - lastVisMs_ < 33) return false;  // 30 FPS cap
  lastVisMs_ = now;

  int pL = 0, pR = 0;
  audio_.readVis(scope_.data(), kScopeSamples, pL, pR);

  // Smooth auto-gain for the oscilloscope (fast down on loud transients, gentle rise up to x12,
  // stays near x1 in silence so quiet noise isn't magnified).
  int scopePk = 0;
  for (int i = 0; i < kScopeSamples; ++i) {
    const int a = scope_[i] < 0 ? -scope_[i] : scope_[i];
    if (a > scopePk) scopePk = a;
  }
  const float wantGain = (scopePk > 180) ? std::clamp(0.88f * 32768.f / static_cast<float>(scopePk), 1.f, 12.f) : 1.f;
  scopeGain_ = (wantGain < scopeGain_) ? wantGain : (scopeGain_ + (wantGain - scopeGain_) * 0.14f);

  const float mL = peakToMeter(pL);
  const float mR = peakToMeter(pR);
  // Instant attack, smooth ballistic decay.
  vuL_ = (mL >= vuL_) ? mL : std::max(0.f, vuL_ * 0.80f - 0.01f);
  vuR_ = (mR >= vuR_) ? mR : std::max(0.f, vuR_ * 0.80f - 0.01f);

  if (mL >= holdL_) {
    holdL_ = mL;
    holdUntilL_ = now + 450;
  } else if (SDL_TICKS_PASSED(now, holdUntilL_)) {
    holdL_ = std::max(vuL_, holdL_ - 0.035f);
  }
  if (mR >= holdR_) {
    holdR_ = mR;
    holdUntilR_ = now + 450;
  } else if (SDL_TICKS_PASSED(now, holdUntilR_)) {
    holdR_ = std::max(vuR_, holdR_ - 0.035f);
  }

  if (pL >= 31800) clipUntilL_ = now + 1200;
  if (pR >= 31800) clipUntilR_ = now + 1200;

  const bool clipActive = (clipUntilL_ && !SDL_TICKS_PASSED(now, clipUntilL_)) ||
                          (clipUntilR_ && !SDL_TICKS_PASSED(now, clipUntilR_));
  const bool muted = audio_.muted();
  const bool stateChanged = (st.playing != lastPlaying_) || (st.recording != lastRecording_) ||
                            (st.step != lastStep_) || (st.page != lastPage_) || (st.pages != lastPages_) ||
                            (st.patLen != lastPatLen_) || (muted != lastMuted_);
  lastPlaying_ = st.playing;
  lastRecording_ = st.recording;
  lastStep_ = st.step;
  lastPage_ = st.page;
  lastPages_ = st.pages;
  lastPatLen_ = st.patLen;
  lastMuted_ = muted;

  const bool active = st.playing || vuL_ > 0.004f || vuR_ > 0.004f || holdL_ > 0.004f || holdR_ > 0.004f ||
                      clipActive || pL > 20 || pR > 20;
  const bool needDraw = active || stateChanged || visActive_;
  visActive_ = active;
  return needDraw;
}

void OsOverlay::drawScope(FbCanvas& fb, int x, int y, int w, int h, bool recording, uint8_t page, uint8_t pages) {
  const uint32_t bg = FbCanvas::from565(ui::kBg);
  const uint32_t dim = FbCanvas::from565(ui::kDim);
  const uint32_t cursor = FbCanvas::from565(ui::kCursor);
  const uint32_t waveCol = FbCanvas::from565(recording ? ui::kRed : ui::kCyan);
  const uint32_t glowCol = FbCanvas::blendColor(bg, waveCol, 56);
  const uint32_t axisCol = FbCanvas::blendColor(bg, dim, 75);

  const int midY = y + h / 2;
  const int maxAmp = (h - 6) / 2;
  if (w <= 4 || maxAmp <= 2) return;

  // Subtle dashed center zero-axis (borderless directly on theme background).
  for (int px = x; px < x + w; px += 6) {
    fb.fillRect(px, midY, 3, 1, axisCol);
  }

  if (audio_.muted()) {
    const uint32_t red = FbCanvas::from565(ui::kRed);
    fb.drawCenteredHd("MUTED", x, y, w, h, true, red);
    return;
  }

  int prevY = midY;
  const float scale = scopeGain_ * static_cast<float>(maxAmp) / 32768.f;
  for (int i = 0; i < w; ++i) {
    const int idx = (i * (kScopeSamples - 1)) / std::max(1, w - 1);
    const int cy = std::clamp(midY - static_cast<int>(scope_[idx] * scale), y + 1, y + h - 3);
    // Soft translucent fill between zero-axis and waveform.
    if (cy < midY) fb.fillRect(x + i, cy, 1, midY - cy, glowCol);
    else if (cy > midY) fb.fillRect(x + i, midY + 1, 1, cy - midY, glowCol);
    // Crisp continuous 2px waveform stroke.
    const int y0 = (i == 0) ? cy : std::min(prevY, cy);
    const int y1 = (i == 0) ? cy : std::max(prevY, cy);
    fb.fillRect(x + i, y0, 1, (y1 - y0) + 2, waveCol);
    prevY = cy;
  }

  if (pages > 1) {
    char pbuf[12];
    std::snprintf(pbuf, sizeof(pbuf), "%u/%u", static_cast<unsigned>(page), static_cast<unsigned>(pages));
    fb.drawTextHd(pbuf, x + w - static_cast<int>(std::strlen(pbuf)) * 14 - 4, y + 2, true, cursor);
  }
}

void OsOverlay::drawVuStereo(FbCanvas& fb, int x, int y, int w, int h, int segs) {
  const uint32_t bg = FbCanvas::from565(ui::kBg);
  const uint32_t card = FbCanvas::from565(ui::kBeatBg);
  const uint32_t text = FbCanvas::from565(ui::kText);
  const uint32_t dim = FbCanvas::from565(ui::kDim);
  const uint32_t green = FbCanvas::from565(ui::kGreen);
  const uint32_t yellow = FbCanvas::from565(ui::kYellow);
  const uint32_t red = FbCanvas::from565(ui::kRed);
  const uint32_t offSeg = FbCanvas::blendColor(bg, card, 175);

  const uint32_t now = SDL_GetTicks();
  const bool clipL = clipUntilL_ && !SDL_TICKS_PASSED(now, clipUntilL_);
  const bool clipR = clipUntilR_ && !SDL_TICKS_PASSED(now, clipUntilR_);

  const int padY = (h >= 60) ? 8 : 3;
  const int gapY = (h >= 60) ? 10 : 6;
  const int rowH = std::max(6, (h - padY * 2 - gapY) / 2);
  const int labelW = 20;
  const int clipW = 26;
  const int barX = x + labelW;
  const int barW = std::max(40, w - labelW - clipW - 6);
  const int segGap = 2;
  const int segW = std::max(3, (barW - (segs - 1) * segGap) / segs);

  auto drawRow = [&](int ry, const char* lbl, float level, float hold, bool clip) {
    fb.drawCenteredHd(lbl, x, ry, labelW - 2, rowH, rowH >= 18, clip ? red : dim);
    const int lit = static_cast<int>(std::lround(level * segs));
    const int holdIdx = (hold > 0.02f) ? std::clamp(static_cast<int>(std::lround(hold * segs)) - 1, 0, segs - 1) : -1;
    const int warnStart = (segs * 2) / 3;
    const int hotStart = (segs * 7) / 8;

    for (int i = 0; i < segs; ++i) {
      const int sx = barX + i * (segW + segGap);
      uint32_t col = offSeg;
      if (i == holdIdx) {
        col = (i >= hotStart) ? red : text;
      } else if (i < lit) {
        col = (i >= hotStart) ? red : (i >= warnStart ? yellow : green);
      }
      fb.fillRect(sx, ry, segW, rowH, col);
    }

    const int cx = x + w - clipW;
    if (clip) {
      fb.fillRect(cx, ry, clipW, rowH, red);
      if (rowH >= 16) fb.drawCenteredHd("PK", cx, ry, clipW, rowH, false, bg);
    } else {
      fb.fillRect(cx, ry, clipW, rowH, offSeg);
    }
  };

  drawRow(y + padY, "L", vuL_, holdL_, clipL);
  drawRow(y + padY + rowH + gapY, "R", vuR_, holdR_, clipR);
}

void OsOverlay::drawSteps(FbCanvas& fb, int x, int y, int w, int h, const BottomPanelState& st, bool numbered) {
  const uint32_t bg = FbCanvas::from565(ui::kBg);
  const uint32_t card = FbCanvas::from565(ui::kBeatBg);
  const uint32_t border = FbCanvas::from565(ui::kLine ? ui::kLine : ui::kDim);
  const uint32_t text = FbCanvas::from565(ui::kText);
  const uint32_t dim = FbCanvas::from565(ui::kDim);
  const uint32_t cursor = FbCanvas::from565(ui::kCursor);
  const uint32_t edit = FbCanvas::from565(ui::kEditCursor);
  const uint32_t red = FbCanvas::from565(ui::kRed);
  const uint32_t beatIdle = FbCanvas::blendColor(card, dim, 55);
  const uint32_t unusedIdle = FbCanvas::blendColor(bg, card, 95);
  const uint32_t unusedBorder = FbCanvas::blendColor(bg, border, 110);

  int stepsX = x;
  int stepsW = w;
  if (st.pages > 1) {
    const int badgeW = 52;
    char pbuf[12];
    std::snprintf(pbuf, sizeof(pbuf), "%u/%u", static_cast<unsigned>(st.page), static_cast<unsigned>(st.pages));
    const uint32_t pCol = st.playing ? (st.recording ? red : cursor) : dim;
    fb.drawCenteredHd(pbuf, x, y, badgeW, h, h >= 20, pCol);
    stepsX = x + badgeW + 6;
    stepsW = w - badgeW - 6;
  }

  constexpr int kSteps = 16;
  const int gapIn = 4;
  const int gapGrp = 14;
  const int totalGaps = 12 * gapIn + 3 * gapGrp;  // 90 px
  const int padW = (stepsW - totalGaps) / kSteps;
  const int usedW = kSteps * padW + totalGaps;
  int px = stepsX + (stepsW - usedW) / 2;
  const int activeStep = static_cast<int>(st.step % 16);
  const int baseStep = (st.page > 0 ? static_cast<int>(st.page - 1) : 0) * 16;

  for (int i = 0; i < kSteps; ++i) {
    const bool inRange = (baseStep + i) < static_cast<int>(st.patLen);
    const bool isBeat = (i % 4) == 0;
    const bool isCur = inRange && (i == activeStep);

    uint32_t fill = !inRange ? unusedIdle : (isBeat ? beatIdle : bg);
    uint32_t bdr = !inRange ? unusedBorder : border;
    uint32_t lblCol = !inRange ? FbCanvas::blendColor(bg, dim, 90) : (isBeat ? text : dim);

    if (st.playing && isCur) {
      fill = st.recording ? red : (i == 0 ? edit : cursor);
      bdr = fill;
      lblCol = bg;
    } else if (!st.playing && isCur) {
      fill = FbCanvas::blendColor(bg, cursor, 48);
      bdr = cursor;
      lblCol = cursor;
    }

    fb.fillRect(px, y, padW, h, fill);
    // Sharp rectangular border (no rounded corners).
    fb.drawRect(px, y, padW, h, bdr);
    if (!st.playing && isCur && padW > 2 && h > 2) {
      fb.drawRect(px + 1, y + 1, padW - 2, h - 2, cursor);
    } else if (inRange && isBeat && !(st.playing && isCur)) {
      fb.fillRect(px + 1, y + 1, padW - 2, 2, dim);
    }

    if (numbered && inRange) {
      char num[8];
      std::snprintf(num, sizeof(num), "%d", baseStep + i + 1);
      fb.drawCenteredHd(num, px, y, padW, h, true, lblCol);
    }

    px += padW + ((i % 4 == 3) ? gapGrp : gapIn);
  }
}

void OsOverlay::draw(FbCanvas& fb, const BottomPanelState& st) {
  const uint32_t bg = FbCanvas::from565(ui::kBg);
  const uint32_t card = FbCanvas::from565(ui::kBeatBg);
  const uint32_t text = FbCanvas::from565(ui::kText);
  const uint32_t dim = FbCanvas::from565(ui::kDim);
  const uint32_t cyan = FbCanvas::from565(ui::kCyan);
  const uint32_t yellow = FbCanvas::from565(ui::kYellow);

  // --- Bottom Musical Visualizer (x: 32..992, y: 662..756, 94 px tall) ---
  const int px = 32, py = 662, pw = 960;
  if (bottomView_ == BottomView::Full) {
    // Top row (60 px): borderless live Scope (614 px) + Stereo L/R VU (326 px)
    drawScope(fb, px, py, 614, 60, st.recording);
    drawVuStereo(fb, px + 634, py + 4, 326, 52, 22);
    // Bottom row (20 px): sharp-bordered 16-step sequencer bar (4x4 groups)
    drawSteps(fb, px, py + 70, pw, 20, st, false);
  } else if (bottomView_ == BottomView::Scope) {
    // Full-height Scope + full-height Stereo VU (shows pass e.g. 2/4 in top-right when >16 steps)
    drawScope(fb, px, py, 614, 92, st.recording, st.page, st.pages);
    drawVuStereo(fb, px + 634, py + 4, 326, 84, 22);
  } else if (bottomView_ == BottomView::Steps) {
    // Wide top Stereo VU + large numbered sharp-bordered 16-step pads
    drawVuStereo(fb, px, py, pw, 32, 48);
    drawSteps(fb, px, py + 42, pw, 48, st, true);
  }

  // --- USB Drive Full Modal ---
  if (usbDriveModal_) {
    const int mx = (fb.width - 840) / 2;
    const int my = (fb.height - 390) / 2;
    const int mw = 840, mh = 390;
    fb.fillRoundedRect(mx, my, mw, mh, 14, bg);
    fb.drawRoundedBorder(mx, my, mw, mh, 14, cyan, 2);
    fb.fillRoundedRect(mx + 2, my + 2, mw - 4, 68, 12, card);
    fb.drawCenteredTracker("USB DRIVE (DTRKDATA)", mx, my + 2, mw, 68, cyan);
    fb.drawCenteredTracker("Connect bottom USB-C to PC/Mac", mx, my + 104, mw, 40, text);
    fb.drawCenteredTracker("Copy projects & WAV to DTRKDATA", mx, my + 160, mw, 40, dim);
    fb.drawCenteredTracker("Eject drive before returning!", mx, my + 224, mw, 40, yellow);
    fb.fillRoundedRect(mx + 140, my + 296, mw - 280, 62, 10, cyan);
    fb.drawCenteredTracker("PRESS B TO EJECT", mx + 140, my + 296, mw - 280, 62, bg);
  }
}

}  // namespace brickos
