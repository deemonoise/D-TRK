#pragma once
#include "button_map.h"
#include <SDL.h>
#include <array>
#include <cstdint>
#include <string>

class LGFX;
class LGFX_Sprite;
namespace ui {
class App;
}

namespace brick {

class Controls {
 public:
  Controls(ui::App& app, LGFX& display);
  ~Controls();
  void press(Button key, bool down);
  void reset();
  void requestQuit();
  void tick();
  bool exiting() const;
  ui::App& app() { return app_; }
  LGFX& display() { return display_; }

 private:
  void tap();
  void arrow(Button key);
  bool navigation(Button key, bool down);
  void pointer(bool on);
  bool held(Button key) const { return held_[static_cast<int>(key)]; }
  ui::App& app_;
  LGFX& display_;
  std::array<bool, static_cast<int>(Button::Count)> held_{};
  bool aUsed_ = false, pointer_ = false;
  int pointerX_ = 240, pointerY_ = 160;
  bool consumeA_ = false, consumeB_ = false, consumeStart_ = false, undoB_ = false;
  bool leftPagePending_ = false, leftPageShift_ = false;
  uint32_t repeatAt_ = 0;
  Button repeatKey_ = Button::Count;
};

class Input {
 public:
  explicit Input(Controls& controls);
  ~Input();
  bool event(const SDL_Event& ev);
  void tick();

  void openButtonMenu();
  void startRemap(uint32_t settleMs = 300);
  void cancelRemap();
  void resetMapping();
  void reloadMapping();

  bool remapping() const { return remapping_; }
  bool suppressDesktopMouse() const;
  const ButtonMap& customMap() const { return customMap_; }

 private:
  static constexpr std::size_t kMaxHats = 4;
  static constexpr uint32_t kStepTimeoutMs = 6000;
  static constexpr uint32_t kNextSettleMs = 250;

  void open(int index);
  void close();
  void calibrateAxes();
  bool shouldLogRaw() const;
  void logRawBinding(Binding binding) const;
  bool remapEvent(const SDL_Event& ev);
  void captureBinding(Binding binding);
  void skipRemapStep();
  void finishRemap();
  void drawRemapOverlay(LGFX_Sprite& s) const;

  Controls& controls_;
  SDL_GameController* controller_ = nullptr;
  SDL_Joystick* joystick_ = nullptr;
  SDL_JoystickID id_ = -1;
  std::array<uint8_t, kMaxHats> hats_{};
  std::array<int8_t, 2> stickDir_{};  // left analog stick mapped to D-pad (-1, 0, +1)
  bool steamDesktop_ = false;
  bool r2Touched_ = false;
  uint32_t r2LastMs_ = 0;
  AxisTracker axisTracker_;
  ButtonMap customMap_;

  bool remapping_ = false;
  std::size_t remapStep_ = 0;
  uint32_t ignoreUntil_ = 0;
  uint32_t stepDeadline_ = 0;
  int lastCountdownSec_ = -1;
  uint32_t settleMs_ = kNextSettleMs;
  ButtonMap draft_;
  std::string lastMappedText_;
};

}  // namespace brick
