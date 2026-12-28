#pragma once
#include "ui_brick_controls.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace brickos {

enum class SysEvent : uint8_t {
  VolumeUp,
  VolumeDown,
  MenuPress,     // Menu button (BTN_MODE)
  F1Press,       // F1 quick button -> Audio Recorder
  F2Press,       // F2 quick button -> Cycle brightness
  PowerShort,    // Short Power press -> Sleep / Wake
  PowerLong,     // Long Power press (>= 1.5 s) -> Clean Power Off
  FnChanged,     // Physical side Fn switch toggled (value = fnOn())
  JackChanged,   // Headphone jack inserted/removed (value = jackPlugged())
};

class EvdevInput {
 public:
  bool begin();
  void close();
  ~EvdevInput() { close(); }

  // Polls all open evdev devices non-blockingly and invokes callbacks.
  void poll(const std::function<void(brick::Button, bool down)>& onButton,
            const std::function<void(SysEvent, bool state)>& onSys);

  // Check for quick cancel during synchronous offline render/export.
  bool pollCancel();

  bool fnSwitchOn() const { return fnOn_; }
  bool headphonePlugged() const { return jackOn_; }

 private:
  struct Dev {
    int fd = -1;
    enum class Kind { Gamepad, Volume, Power, Jack } kind = Kind::Gamepad;
  };
  void scanDevices();
  std::vector<Dev> devs_;
  int hatX_ = 0, hatY_ = 0;
  bool fnOn_ = false;
  bool jackOn_ = false;
  bool powerDown_ = false;
  bool powerLongFired_ = false;
  uint32_t powerDownMs_ = 0;
  uint32_t lastRescanMs_ = 0;
};

}  // namespace brickos
