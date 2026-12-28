#include "evdev_input.h"
#include "hw/input.h"
#include <SDL.h>

#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

namespace brick {
bool xboxFaceLayout() { return false; }
}  // namespace brick

namespace brickos {
namespace {

EvdevInput* gActiveInput = nullptr;

// Exact TrimUI Brick evdev button codes verified via EVIOCGBIT on TRIMUI Brick Controller (event3):
// 304=BTN_SOUTH(B), 305=BTN_EAST(A), 307=BTN_NORTH(X), 308=BTN_WEST(Y),
// 310=BTN_TL(L1), 311=BTN_TR(R1), 312=BTN_TL2(L2), 313=BTN_TR2(R2),
// 314=BTN_SELECT, 315=BTN_START, 316=BTN_MODE(Menu), 256/257/317/318=F1/F2.
brick::Button mapGamepadKey(uint16_t code) {
  switch (code) {
    case BTN_SOUTH: return brick::Button::B;
    case BTN_EAST:  return brick::Button::A;
    case BTN_NORTH: return brick::Button::X;
    case BTN_WEST:  return brick::Button::Y;
    case BTN_TL:    return brick::Button::L1;
    case BTN_TR:    return brick::Button::R1;
    case BTN_TL2:   return brick::Button::L2;
    case BTN_TR2:   return brick::Button::R2;
    case BTN_SELECT: return brick::Button::Select;
    case BTN_START:  return brick::Button::Start;
    case KEY_UP:    return brick::Button::Up;
    case KEY_DOWN:  return brick::Button::Down;
    case KEY_LEFT:  return brick::Button::Left;
    case KEY_RIGHT: return brick::Button::Right;
    default:        return brick::Button::Count;
  }
}

bool readSwitchBit(int fd, int swCode) {
  unsigned char bits[SW_MAX / 8 + 1]{};
  if (ioctl(fd, EVIOCGSW(sizeof(bits)), bits) < 0) return false;
  return (bits[swCode / 8] & (1u << (swCode % 8))) != 0;
}

}  // namespace

bool EvdevInput::begin() {
  close();
  gActiveInput = this;
  scanDevices();
  return !devs_.empty();
}

void EvdevInput::close() {
  for (auto& d : devs_) {
    if (d.fd >= 0) ::close(d.fd);
  }
  devs_.clear();
  if (gActiveInput == this) gActiveInput = nullptr;
}

void EvdevInput::scanDevices() {
  for (auto& d : devs_) {
    if (d.fd >= 0) ::close(d.fd);
  }
  devs_.clear();

  for (int i = 0; i < 16; ++i) {
    char path[32];
    std::snprintf(path, sizeof(path), "/dev/input/event%d", i);
    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) continue;

    char name[128]{};
    if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) < 0) {
      ::close(fd);
      continue;
    }

    Dev d{fd, Dev::Kind::Gamepad};
    if (std::strstr(name, "TRIMUI") || std::strstr(name, "Brick") || std::strstr(name, "Gamepad")) {
      d.kind = Dev::Kind::Gamepad;
      fnOn_ = readSwitchBit(fd, SW_TABLET_MODE);
      SDL_Log("evdev: opened %s (%s) fn=%d", path, name, fnOn_ ? 1 : 0);
      devs_.push_back(d);
    } else if (std::strstr(name, "sunxi-keyboard")) {
      d.kind = Dev::Kind::Volume;
      SDL_Log("evdev: opened %s (%s)", path, name);
      devs_.push_back(d);
    } else if (std::strstr(name, "pek") || std::strstr(name, "power")) {
      d.kind = Dev::Kind::Power;
      SDL_Log("evdev: opened %s (%s)", path, name);
      devs_.push_back(d);
    } else if (std::strstr(name, "Audio Jack") || std::strstr(name, "audiocodec")) {
      d.kind = Dev::Kind::Jack;
      jackOn_ = readSwitchBit(fd, SW_HEADPHONE_INSERT);
      SDL_Log("evdev: opened %s (%s) hp=%d", path, name, jackOn_ ? 1 : 0);
      devs_.push_back(d);
    } else {
      ::close(fd);
    }
  }
  lastRescanMs_ = SDL_GetTicks();
}

void EvdevInput::poll(const std::function<void(brick::Button, bool down)>& onButton,
                      const std::function<void(SysEvent, bool state)>& onSys) {
  // If trimui_inputd started slightly after us, rescan every 1s until Gamepad is attached.
  bool hasGamepad = false;
  for (const auto& d : devs_)
    if (d.kind == Dev::Kind::Gamepad) hasGamepad = true;
  const uint32_t now = SDL_GetTicks();
  if (!hasGamepad && now - lastRescanMs_ >= 1000) {
    scanDevices();
  }

  // Check long-press Power (>= 1500 ms -> PowerLong).
  if (powerDown_ && !powerLongFired_ && (now - powerDownMs_) >= 1500) {
    powerLongFired_ = true;
    onSys(SysEvent::PowerLong, true);
  }

  for (auto& d : devs_) {
    struct input_event ev{};
    while (read(d.fd, &ev, sizeof(ev)) == static_cast<ssize_t>(sizeof(ev))) {
      if (d.kind == Dev::Kind::Gamepad) {
        if (ev.type == EV_ABS) {
          if (ev.code == ABS_HAT0X) {
            const int next = (ev.value < 0) ? -1 : (ev.value > 0 ? 1 : 0);
            if (next != hatX_) {
              if (hatX_ < 0) onButton(brick::Button::Left, false);
              if (hatX_ > 0) onButton(brick::Button::Right, false);
              if (next < 0) onButton(brick::Button::Left, true);
              if (next > 0) onButton(brick::Button::Right, true);
              hatX_ = next;
            }
          } else if (ev.code == ABS_HAT0Y) {
            const int next = (ev.value < 0) ? -1 : (ev.value > 0 ? 1 : 0);
            if (next != hatY_) {
              if (hatY_ < 0) onButton(brick::Button::Up, false);
              if (hatY_ > 0) onButton(brick::Button::Down, false);
              if (next < 0) onButton(brick::Button::Up, true);
              if (next > 0) onButton(brick::Button::Down, true);
              hatY_ = next;
            }
          }
        } else if (ev.type == EV_SW && ev.code == SW_TABLET_MODE) {
          const bool on = ev.value != 0;
          if (on != fnOn_) {
            fnOn_ = on;
            onSys(SysEvent::FnChanged, fnOn_);
          }
        } else if (ev.type == EV_KEY && ev.value != 2) {
          const bool down = ev.value != 0;
          if (ev.code == BTN_MODE) {
            if (down) onSys(SysEvent::MenuPress, true);
          } else if (ev.code == BTN_0 || ev.code == BTN_THUMBL) {
            if (down) onSys(SysEvent::F1Press, true);
          } else if (ev.code == BTN_1 || ev.code == BTN_THUMBR) {
            if (down) onSys(SysEvent::F2Press, true);
          } else if (ev.code == KEY_VOLUMEUP) {
            if (down) onSys(SysEvent::VolumeUp, true);
          } else if (ev.code == KEY_VOLUMEDOWN) {
            if (down) onSys(SysEvent::VolumeDown, true);
          } else {
            const auto b = mapGamepadKey(ev.code);
            if (b != brick::Button::Count) onButton(b, down);
          }
        }
      } else if (d.kind == Dev::Kind::Volume) {
        if (ev.type == EV_KEY && ev.value >= 1) {
          if (ev.code == KEY_VOLUMEUP) onSys(SysEvent::VolumeUp, true);
          else if (ev.code == KEY_VOLUMEDOWN) onSys(SysEvent::VolumeDown, true);
        }
      } else if (d.kind == Dev::Kind::Power) {
        if (ev.type == EV_KEY && ev.code == KEY_POWER) {
          if (ev.value == 1) {
            powerDown_ = true;
            powerLongFired_ = false;
            powerDownMs_ = SDL_GetTicks();
          } else if (ev.value == 0) {
            if (powerDown_ && !powerLongFired_) {
              onSys(SysEvent::PowerShort, true);
            }
            powerDown_ = false;
          }
        }
      } else if (d.kind == Dev::Kind::Jack) {
        if (ev.type == EV_SW && ev.code == SW_HEADPHONE_INSERT) {
          const bool plugged = ev.value != 0;
          if (plugged != jackOn_) {
            jackOn_ = plugged;
            onSys(SysEvent::JackChanged, jackOn_);
          }
        }
      }
    }
  }
}

bool EvdevInput::pollCancel() {
  for (auto& d : devs_) {
    if (d.kind != Dev::Kind::Gamepad) continue;
    struct input_event ev{};
    while (read(d.fd, &ev, sizeof(ev)) == static_cast<ssize_t>(sizeof(ev))) {
      if (ev.type == EV_KEY && ev.value == 1 && (ev.code == BTN_NORTH || ev.code == BTN_START)) {
        return true;
      }
    }
  }
  return false;
}

}  // namespace brickos

// Synchronous cancel hook used during offline WAV export / bounce.
namespace hw {
void inputBegin() {}
bool inputPoll(InputEvent& out, TickType_t) {
  if (brickos::gActiveInput && brickos::gActiveInput->pollCancel()) {
    out = {InputType::EncLong, 0, false};
    return true;
  }
  return false;
}
}  // namespace hw
