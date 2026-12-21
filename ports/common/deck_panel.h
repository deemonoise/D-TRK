#pragma once
#include <SDL.h>
#include <array>
#include <climits>
#include <cstdint>

class LGFX;
namespace ui {
class App;
}

namespace brick {

// Studio Deck virtual control surface for 1280x800 displays (Steam Deck / wide Linux).
// Renders around the pixel-perfect 960x640 (2x) tracker viewport:
//   - Bottom bar (960x160): 8 large multitouch pads (PERF / MUTE / PADS modes)
//   - Right column (320x800): Transport/Actions, Scene Crossfader, and XY PAD / LIVE KNOBS
class DeckPanel {
 public:
  static constexpr int64_t kMouseId = INT64_MIN;

  enum class BottomMode : uint8_t { Perf, Mute, Pads };
  enum class RightMode : uint8_t { XyPad, Knobs };

  DeckPanel(ui::App& app, LGFX& display);
  ~DeckPanel();

  // Returns true if the event was handled by the Deck panel (should not go to tracker touch).
  bool pointerDown(int64_t id, int lx, int ly);
  bool pointerMove(int64_t id, int lx, int ly);
  bool pointerUp(int64_t id, int lx, int ly);

  void releaseAll();
  void sync();  // Keep latch visuals and right-stick knob motion in sync.
  void rightStickAxis(int axis, int16_t rawValue);  // axis: 0 = X, 1 = Y
  void rightStickClick();                           // R3: latch XY or toggle XY PAD / KNOBS
  void draw(SDL_Renderer* r, bool panelsVisible) const;

  BottomMode bottomMode() const { return bottomMode_; }
  RightMode rightMode() const { return rightMode_; }
  bool latch() const { return latch_; }
  int selectedKnob() const { return selectedKnob_; }
  bool xyLatched() const { return xyLatched_; }
  int xyX() const { return xyX_; }
  int xyY() const { return xyY_; }
  int effectiveKnobValue(int knobIdx, bool* modulated = nullptr) const;

 private:
  enum class Target : uint8_t { None, PerfPad, NotePad, Fill, Xfade, XyPad, Knob, Button };
  struct PointerSlot {
    bool active = false;
    int64_t id = 0;
    Target target = Target::None;
    int index = -1;
    int note = -1;
  };

  static constexpr int kMaxPointers = 10;

  PointerSlot* findSlot(int64_t id);
  PointerSlot* allocSlot(int64_t id);
  void releaseSlot(PointerSlot& slot);
  void releaseLatched();
  void setXfadeFromX(int lx);
  void setKnobValue(int knobIdx, int value);
  int getKnobValue(int knobIdx) const;
  void setKnobFromY(int knobIdx, int ly);
  bool hasPointerXy() const;
  bool hasPointerKnob(int knobIdx) const;
  void clearLiveKnob(int knobIdx = -1);
  int padMidiNote(int padIdx) const;
  bool isPadHeldNote(int note) const;
  void ensureFonts(SDL_Renderer* r) const;
  void drawTextHd(SDL_Renderer* r, const char* text, int x, int y, bool bold, uint16_t color) const;
  void drawCenteredHd(SDL_Renderer* r, const char* text, const SDL_Rect& box, bool bold, uint16_t color,
                      int yOffset = 0) const;

  ui::App& app_;
  LGFX& display_;
  mutable SDL_Texture* boldTex_ = nullptr;
  mutable SDL_Texture* smallTex_ = nullptr;
  BottomMode bottomMode_ = BottomMode::Perf;
  RightMode rightMode_ = RightMode::XyPad;
  bool latch_ = false;
  bool muteBank2_ = false;
  bool muteSoloMode_ = false;
  bool kitBank2_ = false;
  int padOctave_ = 4;  // C4 base
  uint8_t perfLatchMask_ = 0;
  bool xyLatched_ = false;
  int xyX_ = 148, xyY_ = 192;
  float rStickX_ = 0.f, rStickY_ = 0.f;
  bool rStickXyActive_ = false;
  int8_t rStickKnobDir_ = 0;
  int selectedKnob_ = 0;
  bool knobStickActive_ = false;
  float rStickKnobAccum_ = 0.f;
  uint32_t lastSyncMs_ = 0;
  int liveKnobTrack_ = -1;
  uint8_t liveKnobMask_ = 0;
  uint8_t liveKnobVal_[4] = {};
  bool liveKnobRecLatched_ = false;
  uint32_t liveKnobRecLoop_ = 0;
  bool rStickKnobMoving_ = false;
  std::array<PointerSlot, kMaxPointers> slots_{};
};

}  // namespace brick
