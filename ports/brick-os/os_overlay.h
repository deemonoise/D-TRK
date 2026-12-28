#pragma once
#include "alsa_audio.h"
#include "brick_hw.h"
#include "hw/lgfx_config.h"
#include "ui_brick_controls.h"

#include <array>
#include <cstdint>
#include <string>

namespace brickos {

enum class BottomView : uint8_t {
  Full = 0,   // Scope + Stereo VU + 16-step bar
  Scope = 1,  // Tall Scope + tall Stereo VU
  Steps = 2,  // Wide Stereo VU + large numbered 16-step pads
  Count = 3,
};

struct BottomPanelState {
  bool playing = false;
  bool recording = false;
  uint8_t step = 0;    // st.pos % 16
  uint8_t page = 1;    // 1-based 16-step pass (st.pos / 16 + 1)
  uint8_t pages = 1;   // total 16-step passes ((patLen + 15) / 16)
  uint8_t patLen = 16; // pattern length in steps
};

class OsOverlay {
 public:
  OsOverlay(BrickHw& hw, AlsaAudio& audio) : hw_(hw), audio_(audio) {}

  bool usbDriveModal() const { return usbDriveModal_; }
  FnAction fnAction() const { return fnAction_; }
  void setFnAction(FnAction a) { fnAction_ = a; }

  BottomView bottomView() const { return bottomView_; }
  void setBottomView(BottomView v) { bottomView_ = v; }

  static const char* fnActionShortName(FnAction a);
  static const char* usbModeShortName(UsbMode m);
  static const char* ledModeShortName(LedMode m);
  static const char* ledColorShortName(LedColor c);
  static const char* bottomViewShortName(BottomView v);

  void loadConfig();
  void saveConfig() const;

  bool enterUsbDriveMode(std::string* errOut = nullptr);
  void exitUsbDriveMode();

  // Consumes buttons while USB Drive modal is active.
  bool handleButton(brick::Button b, bool down);

  // Samples live audio scope/VU at ~30 FPS. Returns true if the bottom visualizer needs a fast redraw.
  bool updateVis(const BottomPanelState& st);

  // Renders the clean bottom visualizer and the USB Drive modal (when active).
  void draw(FbCanvas& fb, const BottomPanelState& st);

 private:
  void drawScope(FbCanvas& fb, int x, int y, int w, int h, bool recording, uint8_t page = 1, uint8_t pages = 1);
  void drawVuStereo(FbCanvas& fb, int x, int y, int w, int h, int segs);
  void drawSteps(FbCanvas& fb, int x, int y, int w, int h, const BottomPanelState& st, bool numbered);

  BrickHw& hw_;
  AlsaAudio& audio_;
  bool usbDriveModal_ = false;
  FnAction fnAction_ = FnAction::Mute;
  BottomView bottomView_ = BottomView::Full;

  // Live visualizer state (updated at ~30 Hz in updateVis).
  static constexpr int kScopeSamples = 512;
  std::array<int16_t, kScopeSamples> scope_{};
  float scopeGain_ = 1.f;
  float vuL_ = 0.f;
  float vuR_ = 0.f;
  float holdL_ = 0.f;
  float holdR_ = 0.f;
  uint32_t holdUntilL_ = 0;
  uint32_t holdUntilR_ = 0;
  uint32_t clipUntilL_ = 0;
  uint32_t clipUntilR_ = 0;
  uint32_t lastVisMs_ = 0;
  bool lastPlaying_ = false;
  bool lastRecording_ = false;
  bool lastMuted_ = false;
  uint8_t lastStep_ = 0xFF;
  uint8_t lastPage_ = 0;
  uint8_t lastPages_ = 0;
  uint8_t lastPatLen_ = 0;
  bool visActive_ = false;
};

}  // namespace brickos
