#include "ui_brick_controls.h"
#include "brick/input_profile.h"
#include "rg35xxsp/input_profile.h"
#include "ui/app.h"
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace brick {
bool xboxFaceLayout() {
  const char* env = SDL_getenv("DTRK_FACE_LAYOUT");
  if (env && *env) {
    if (std::strcmp(env, "xbox") == 0) return true;
    if (std::strcmp(env, "nintendo") == 0) return false;
  }
#if defined(__x86_64__) || defined(_M_X64)
  return true;
#else
  return false;
#endif
}
namespace {
using B = Button;

const ButtonMap* gActiveCustomMap = nullptr;

// Overlay layout (480x320 logical coordinates).
constexpr int kBoxX = 36, kBoxY = 32, kBoxW = 408, kBoxH = 256;
constexpr int kSkipX = 52, kSkipY = 252, kBtnW = 176, kBtnH = 24;
constexpr int kCancelX = 252, kCancelY = 252;

bool hitRect(int px, int py, int x, int y, int w, int h) {
  return px >= x && px < x + w && py >= y && py < y + h;
}

B keyboard(SDL_Keycode key) {
  switch (key) {
    case SDLK_LEFT:
      return B::Left;
    case SDLK_RIGHT:
      return B::Right;
    case SDLK_UP:
      return B::Up;
    case SDLK_DOWN:
      return B::Down;
    case SDLK_z:
      return B::B;
    case SDLK_x:
      return B::A;
    case SDLK_a:
      return B::Y;
    case SDLK_s:
      return B::X;
    case SDLK_q:
      return B::L1;
    case SDLK_w:
      return B::R1;
    case SDLK_LSHIFT:
      return B::L2;
    case SDLK_e:
      return B::R2;
    case SDLK_TAB:
      return B::Select;
    case SDLK_RETURN:
      return B::Start;
    default:
      return B::Count;
  }
}

B controller(int key) {
  const bool xbox = xboxFaceLayout();
  switch (key) {
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
      return B::Left;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
      return B::Right;
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
      return B::Up;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
      return B::Down;
    case SDL_CONTROLLER_BUTTON_A:
      return xbox ? B::A : B::B;
    case SDL_CONTROLLER_BUTTON_B:
      return xbox ? B::B : B::A;
    case SDL_CONTROLLER_BUTTON_X:
      return xbox ? B::X : B::Y;
    case SDL_CONTROLLER_BUTTON_Y:
      return xbox ? B::Y : B::X;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
      return B::L1;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
      return B::R1;
    case SDL_CONTROLLER_BUTTON_BACK:
      return B::Select;
    case SDL_CONTROLLER_BUTTON_START:
      return B::Start;
    default:
      return B::Count;
  }
}

template <std::size_t Count>
B rawButton(int id, int firstId, const B (&buttons)[Count]) {
  const int index = id - firstId;
  return index >= 0 && static_cast<std::size_t>(index) < Count ? buttons[index] : B::Count;
}

bool isBrick(const char* name) { return name && std::strcmp(name, kControllerName) == 0; }
bool isSp(const char* name) { return name && std::strcmp(name, rg35xxsp::kControllerName) == 0; }

B handheldButton(const char* name, int id) {
  if (isBrick(name)) return rawButton(id, kFirstButtonId, kButtons);
  if (isSp(name)) return rawButton(id, rg35xxsp::kFirstButtonId, rg35xxsp::kButtons);
  return B::Count;
}

void drawCentered(LGFX_Sprite& s, const char* text, int boxX, int boxW, int y, int charW = ui::kCharW) {
  const int len = static_cast<int>(std::strlen(text));
  const int x = boxX + std::max(0, (boxW - len * charW) / 2);
  s.drawString(text, x, y);
}

}  // namespace

Input::Input(Controls& controls) : controls_(controls) {
  const char* sd = SDL_getenv("DTRK_STEAM_DESKTOP");
  steamDesktop_ = sd && std::strcmp(sd, "1") == 0;
  reloadMapping();
  gActiveCustomMap = &customMap_;
  controls_.app().enterBrickButtons = [this] { openButtonMenu(); };
  controls_.app().brickButtonsCustom = [this] { return customMap_.active(); };
  for (int i = 0; i < SDL_NumJoysticks() && id_ < 0; ++i) open(i);
}

Input::~Input() {
  cancelRemap();
  controls_.app().enterBrickButtons = {};
  controls_.app().brickButtonsCustom = {};
  if (gActiveCustomMap == &customMap_) gActiveCustomMap = nullptr;
  close();
}

void Input::reloadMapping() {
  const auto path = ButtonMap::configPath();
  std::error_code ec;
  const bool exists = !path.empty() && std::filesystem::is_regular_file(path, ec);
  if (exists) {
    customMap_.load(path);
    if (customMap_.active()) {
      SDL_Log("Input: loaded %d custom bindings from %s", customMap_.mappedCount(), path.c_str());
    } else if (customMap_.logRaw()) {
      SDL_Log("Input: raw input logging enabled via %s", path.c_str());
    } else {
      SDL_Log("Input: ignoring %s (no valid bindings)", path.c_str());
    }
  } else {
    customMap_.clear();
  }
}

void Input::calibrateAxes() {
  axisTracker_.reset();
  if (!joystick_) return;
  const int axes = std::min<int>(SDL_JoystickNumAxes(joystick_), static_cast<int>(AxisTracker::kMaxAxes));
  for (int i = 0; i < axes; ++i) {
    axisTracker_.calibrate(i, SDL_JoystickGetAxis(joystick_, i));
  }
}

bool Input::shouldLogRaw() const {
  if (customMap_.logRaw()) return true;
  if (customMap_.active() || !joystick_ || controller_) return false;
  const char* name = SDL_JoystickName(joystick_);
  return !isBrick(name) && !isSp(name);
}

void Input::logRawBinding(Binding binding) const {
  if (!binding.valid() || !shouldLogRaw()) return;
  const std::string text = formatBinding(binding);
  SDL_Log("Input raw: %s", text.c_str());
  std::fflush(stdout);
  std::fflush(stderr);
}

void Input::open(int index) {
  if (id_ >= 0) return;
  const char* name = SDL_JoystickNameForIndex(index);
  if (isBrick(name) || isSp(name)) {
    joystick_ = SDL_JoystickOpen(index);
  } else if (SDL_IsGameController(index)) {
    controller_ = SDL_GameControllerOpen(index);
    if (controller_) joystick_ = SDL_GameControllerGetJoystick(controller_);
  } else {
    // Open unknown joysticks in raw mode so controls.cfg and the remap wizard work without gamecontrollerdb.
    joystick_ = SDL_JoystickOpen(index);
  }
  if (!joystick_) return;
  id_ = SDL_JoystickInstanceID(joystick_);
  hats_.fill(0);
  const int hats = std::min<int>(SDL_JoystickNumHats(joystick_), static_cast<int>(kMaxHats));
  for (int h = 0; h < hats; ++h) hats_[static_cast<std::size_t>(h)] = SDL_JoystickGetHat(joystick_, h);
  calibrateAxes();

  char guidStr[64] = {};
  SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(joystick_), guidStr, sizeof(guidStr));
  const char* mode = customMap_.active() ? "custom" : (controller_ ? "gamecontroller" : "raw");
  SDL_Log("Input: opened \"%s\" guid=%s buttons=%d hats=%d axes=%d mode=%s",
          name ? name : "unknown", guidStr, SDL_JoystickNumButtons(joystick_),
          SDL_JoystickNumHats(joystick_), SDL_JoystickNumAxes(joystick_), mode);
}

void Input::close() {
  if (controller_)
    SDL_GameControllerClose(controller_);
  else if (joystick_)
    SDL_JoystickClose(joystick_);
  controller_ = nullptr;
  joystick_ = nullptr;
  id_ = -1;
  hats_.fill(0);
  stickDir_.fill(0);
  r2Touched_ = false;
  axisTracker_.reset();
}

bool Input::suppressDesktopMouse() const {
  if (!steamDesktop_ || !controller_) return false;
  if (r2Touched_) return true;
  return r2LastMs_ != 0 && (SDL_GetTicks() - r2LastMs_) < 180;
}

void Input::openButtonMenu() {
  enum : int { kMap = 1, kReset = 2, kCancel = 3 };
  std::error_code ec;
  const auto path = ButtonMap::configPath();
  const bool hasCustom = customMap_.active() || customMap_.logRaw() ||
                         (!path.empty() && std::filesystem::exists(path, ec));
  const ui::MenuItem items[] = {
      {"Map buttons...", kMap, true},
      {"Reset to defaults", kReset, hasCustom},
      {"Cancel", kCancel, true},
  };
  controls_.app().menu().open("BUTTON MAPPING", items, 3, [this](int id) {
    if (id == kMap) startRemap();
    else if (id == kReset) resetMapping();
  });
  controls_.app().invalidate();
}

void Input::startRemap(uint32_t settleMs) {
  controls_.reset();
  calibrateAxes();
  if (joystick_) {
    const int hats = std::min<int>(SDL_JoystickNumHats(joystick_), static_cast<int>(kMaxHats));
    for (int h = 0; h < hats; ++h) hats_[static_cast<std::size_t>(h)] = SDL_JoystickGetHat(joystick_, h);
  }
  remapping_ = true;
  remapStep_ = 0;
  draft_.clear();
  lastMappedText_.clear();
  settleMs_ = settleMs;
  const uint32_t now = SDL_GetTicks();
  ignoreUntil_ = now + settleMs;
  stepDeadline_ = now + kStepTimeoutMs;
  lastCountdownSec_ = static_cast<int>((kStepTimeoutMs + 999) / 1000);
  controls_.display().overlay = [this](LGFX_Sprite& s) { drawRemapOverlay(s); };
  controls_.app().invalidate();
}

void Input::cancelRemap() {
  if (!remapping_) return;
  remapping_ = false;
  controls_.display().overlay = {};
  controls_.reset();
  controls_.app().toast("CANCEL");
  controls_.app().invalidate();
}

void Input::resetMapping() {
  controls_.reset();
  ButtonMap::removeFile(ButtonMap::configPath());
  customMap_.clear();
  SDL_Log("Input: reset to built-in button mapping");
  controls_.app().toast("DEFAULT BUTTONS");
  controls_.app().invalidate();
}

void Input::captureBinding(Binding binding) {
  if (!remapping_ || remapStep_ >= kButtonCount) return;
  const Button target = kButtonOrder[remapStep_];
  draft_.set(target, binding, true);
  char buf[40];
  std::snprintf(buf, sizeof(buf), "LAST: %s -> %s", buttonLabel(target), formatBinding(binding).c_str());
  lastMappedText_ = buf;
  ++remapStep_;
  if (remapStep_ >= kButtonCount) {
    finishRemap();
    return;
  }
  const uint32_t now = SDL_GetTicks();
  ignoreUntil_ = now + settleMs_;
  stepDeadline_ = now + kStepTimeoutMs;
  lastCountdownSec_ = static_cast<int>((kStepTimeoutMs + 999) / 1000);
  controls_.app().invalidate();
}

void Input::skipRemapStep() {
  if (!remapping_ || remapStep_ >= kButtonCount) return;
  const Button target = kButtonOrder[remapStep_];
  char buf[40];
  std::snprintf(buf, sizeof(buf), "LAST: %s SKIPPED", buttonLabel(target));
  lastMappedText_ = buf;
  ++remapStep_;
  if (remapStep_ >= kButtonCount) {
    finishRemap();
    return;
  }
  const uint32_t now = SDL_GetTicks();
  ignoreUntil_ = now + settleMs_;
  stepDeadline_ = now + kStepTimeoutMs;
  lastCountdownSec_ = static_cast<int>((kStepTimeoutMs + 999) / 1000);
  controls_.app().invalidate();
}

void Input::finishRemap() {
  remapping_ = false;
  controls_.display().overlay = {};
  controls_.reset();
  if (draft_.mappedCount() == 0) {
    controls_.app().toast("NO BUTTONS MAPPED");
    controls_.app().invalidate();
    return;
  }
  draft_.setLogRaw(customMap_.logRaw());
  const auto path = ButtonMap::configPath();
  const bool saved = draft_.save(path);
  customMap_ = draft_;
  calibrateAxes();
  SDL_Log("Input: saved %d custom bindings to %s (%s)", customMap_.mappedCount(), path.c_str(),
          saved ? "ok" : "write failed");
  controls_.app().toast(saved ? "BUTTONS SAVED" : "SAVE FAILED");
  controls_.app().invalidate();
}

void Input::tick() {
  if (!remapping_) return;
  const uint32_t now = SDL_GetTicks();
  if (SDL_TICKS_PASSED(now, stepDeadline_)) {
    skipRemapStep();
    return;
  }
  const int sec = static_cast<int>((stepDeadline_ - now + 999) / 1000);
  if (sec != lastCountdownSec_) {
    lastCountdownSec_ = sec;
    controls_.app().invalidate();
  }
}

void Input::drawRemapOverlay(LGFX_Sprite& s) const {
  if (!remapping_ || remapStep_ >= kButtonCount) return;
  s.setFont(ui::font());
  s.setTextSize(1);

  // Modal background & border.
  s.fillRect(kBoxX, kBoxY, kBoxW, kBoxH, ui::kMenuBg);
  s.drawRect(kBoxX, kBoxY, kBoxW, kBoxH, ui::kMenuBorder);
  s.drawRect(kBoxX + 1, kBoxY + 1, kBoxW - 2, kBoxH - 2, ui::kMenuBorder);

  // Header bar.
  s.fillRect(kBoxX + 2, kBoxY + 2, kBoxW - 4, 24, ui::kBeatBg);
  s.setTextColor(ui::kText);
  s.drawString("MAP BUTTONS", kBoxX + 12, kBoxY + 6);
  char progress[16];
  std::snprintf(progress, sizeof(progress), "%u / %u", static_cast<unsigned>(remapStep_ + 1),
                static_cast<unsigned>(kButtonCount));
  s.setTextColor(ui::kCursor);
  s.drawString(progress, kBoxX + kBoxW - 12 - static_cast<int>(std::strlen(progress)) * ui::kCharW, kBoxY + 6);

  // Detected controller line.
  if (joystick_) {
    const char* rawName = SDL_JoystickName(joystick_);
    char nameBuf[48];
    std::snprintf(nameBuf, sizeof(nameBuf), "%.46s", rawName ? rawName : "Controller");
    s.setTextColor(ui::kDim);
    drawCentered(s, nameBuf, kBoxX + 8, kBoxW - 16, kBoxY + 34);
  } else {
    s.setTextColor(ui::kYellow);
    drawCentered(s, "NO CONTROLLER DETECTED", kBoxX + 8, kBoxW - 16, kBoxY + 34);
  }

  // Main prompt box.
  const Button target = kButtonOrder[remapStep_];
  const int pX = kBoxX + 16, pY = kBoxY + 56, pW = kBoxW - 32, pH = 66;
  s.fillRect(pX, pY, pW, pH, ui::kBg);
  s.drawRect(pX, pY, pW, pH, ui::kLine ? ui::kLine : ui::kDim);
  s.setTextColor(ui::kDim);
  drawCentered(s, "PRESS BUTTON FOR:", pX, pW, pY + 8);
  s.setTextColor(ui::kCursor);
  s.setTextSize(2);
  drawCentered(s, buttonLabel(target), pX, pW, pY + 28, ui::kCharW * 2);
  s.setTextSize(1);

  // Status & countdown row.
  const int statusY = kBoxY + 130;
  if (!lastMappedText_.empty()) {
    s.setTextColor(ui::kGreen);
    s.drawString(lastMappedText_.c_str(), kBoxX + 16, statusY);
  } else if (customMap_.active() && customMap_.get(target).valid()) {
    char curBuf[32];
    std::snprintf(curBuf, sizeof(curBuf), "CURRENT: %s", formatBinding(customMap_.get(target)).c_str());
    s.setTextColor(ui::kDim);
    s.drawString(curBuf, kBoxX + 16, statusY);
  } else {
    s.setTextColor(ui::kDim);
    s.drawString("PRESS ANY BUTTON/HAT/AXIS", kBoxX + 16, statusY);
  }
  char skipBuf[16];
  const int sec = std::max(0, lastCountdownSec_);
  std::snprintf(skipBuf, sizeof(skipBuf), "SKIP %ds", sec);
  s.setTextColor(ui::kYellow);
  s.drawString(skipBuf, kBoxX + kBoxW - 16 - static_cast<int>(std::strlen(skipBuf)) * ui::kCharW, statusY);

  // 14-button progress grid (2 rows x 7 chips).
  constexpr int kCols = 7, kChipW = 52, kChipH = 22, kGap = 4;
  const int gridW = kCols * kChipW + (kCols - 1) * kGap;
  const int gridX = kBoxX + (kBoxW - gridW) / 2;
  const int gridY = kBoxY + 156;
  for (std::size_t i = 0; i < kButtonCount; ++i) {
    const int row = static_cast<int>(i / kCols);
    const int col = static_cast<int>(i % kCols);
    const int cx = gridX + col * (kChipW + kGap);
    const int cy = gridY + row * (kChipH + kGap);
    const Button b = kButtonOrder[i];
    const bool isCur = i == remapStep_;
    const bool mapped = draft_.get(b).valid();
    const bool skipped = i < remapStep_ && !mapped;
    const uint16_t fill = isCur ? ui::kSelBg : ui::kBg;
    const uint16_t border = isCur ? ui::kCursor : (mapped ? ui::kGreen : (skipped ? ui::kDim : ui::kBeatBg));
    const uint16_t fg = isCur ? ui::kCursor : (mapped ? ui::kGreen : (skipped ? ui::kDim : ui::kText));
    s.fillRect(cx, cy, kChipW, kChipH, fill);
    s.drawRect(cx, cy, kChipW, kChipH, border);
    s.setTextColor(fg);
    drawCentered(s, buttonShortLabel(b), cx, kChipW, cy + 3);
  }

  // Bottom action buttons.
  s.fillRect(kSkipX, kSkipY, kBtnW, kBtnH, ui::kBeatBg);
  s.drawRect(kSkipX, kSkipY, kBtnW, kBtnH, ui::kDim);
  s.setTextColor(ui::kText);
  drawCentered(s, "SKIP (TAB)", kSkipX, kBtnW, kSkipY + 4);

  s.fillRect(kCancelX, kCancelY, kBtnW, kBtnH, ui::kBeatBg);
  s.drawRect(kCancelX, kCancelY, kBtnW, kBtnH, ui::kDim);
  s.setTextColor(ui::kText);
  drawCentered(s, "CANCEL (ESC)", kCancelX, kBtnW, kCancelY + 4);
}

bool Input::remapEvent(const SDL_Event& e) {
  const uint32_t now = SDL_GetTicks();
  switch (e.type) {
    case SDL_QUIT:
      cancelRemap();
      return false;
    case SDL_WINDOWEVENT:
      return false;
    case SDL_JOYDEVICEADDED:
      open(e.jdevice.which);
      controls_.app().invalidate();
      return true;
    case SDL_JOYDEVICEREMOVED:
      if (e.jdevice.which == id_) {
        close();
        for (int i = 0; i < SDL_NumJoysticks() && id_ < 0; ++i) open(i);
        controls_.app().invalidate();
      }
      return true;
    case SDL_KEYDOWN:
      if (!e.key.repeat) {
        if (e.key.keysym.sym == SDLK_ESCAPE) {
          cancelRemap();
        } else if (e.key.keysym.sym == SDLK_TAB || e.key.keysym.sym == SDLK_SPACE ||
                   e.key.keysym.sym == SDLK_RIGHT) {
          skipRemapStep();
        }
      }
      return true;
    case SDL_KEYUP:
      return true;
    case SDL_MOUSEBUTTONDOWN:
      if (e.button.button == SDL_BUTTON_LEFT) {
        if (hitRect(e.button.x, e.button.y, kSkipX, kSkipY, kBtnW, kBtnH)) {
          skipRemapStep();
        } else if (hitRect(e.button.x, e.button.y, kCancelX, kCancelY, kBtnW, kBtnH)) {
          cancelRemap();
        }
      }
      return true;
    case SDL_MOUSEBUTTONUP:
    case SDL_MOUSEMOTION:
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP:
    case SDL_CONTROLLERAXISMOTION:
      return true;
    case SDL_JOYBUTTONDOWN:
      if ((id_ < 0 || e.jbutton.which == id_) && SDL_TICKS_PASSED(now, ignoreUntil_)) {
        captureBinding({Binding::Kind::Button, e.jbutton.button, 0});
      }
      return true;
    case SDL_JOYBUTTONUP:
      return true;
    case SDL_JOYHATMOTION:
      if ((id_ < 0 || e.jhat.which == id_) && e.jhat.hat < kMaxHats) {
        const uint8_t prev = hats_[e.jhat.hat];
        hats_[e.jhat.hat] = e.jhat.value;
        const uint8_t rising = static_cast<uint8_t>(e.jhat.value & ~prev);
        if (rising && SDL_TICKS_PASSED(now, ignoreUntil_)) {
          const uint8_t bits[] = {SDL_HAT_UP, SDL_HAT_RIGHT, SDL_HAT_DOWN, SDL_HAT_LEFT};
          for (uint8_t bit : bits) {
            if (rising & bit) {
              captureBinding({Binding::Kind::Hat, e.jhat.hat, static_cast<int8_t>(bit)});
              break;
            }
          }
        }
      }
      return true;
    case SDL_JOYAXISMOTION:
      if (id_ < 0 || e.jaxis.which == id_) {
        if (!SDL_TICKS_PASSED(now, ignoreUntil_)) {
          axisTracker_.calibrate(e.jaxis.axis, e.jaxis.value);
        } else {
          const int8_t prev = axisTracker_.state(e.jaxis.axis);
          const int8_t cur = axisTracker_.update(e.jaxis.axis, e.jaxis.value);
          if (prev == 0 && cur != 0) {
            captureBinding({Binding::Kind::Axis, e.jaxis.axis, cur});
          }
        }
      }
      return true;
    default:
      return false;
  }
}

bool Input::event(const SDL_Event& e) {
  if (remapping_) return remapEvent(e);

  switch (e.type) {
    case SDL_KEYDOWN:
    case SDL_KEYUP:
      if (!e.key.repeat) {
        if (steamDesktop_ && controller_) {
          const SDL_Keycode sym = e.key.keysym.sym;
          if (sym == SDLK_RETURN || sym == SDLK_TAB || sym == SDLK_LEFT || sym == SDLK_RIGHT ||
              sym == SDLK_UP || sym == SDLK_DOWN) {
            break;
          }
        }
        controls_.press(keyboard(e.key.keysym.sym), e.type == SDL_KEYDOWN);
      }
      break;
    case SDL_JOYDEVICEADDED:
      open(e.jdevice.which);
      break;
    case SDL_JOYDEVICEREMOVED:
      if (e.jdevice.which == id_) {
        controls_.reset();
        close();
        for (int i = 0; i < SDL_NumJoysticks() && id_ < 0; ++i) open(i);
      }
      break;
    case SDL_JOYBUTTONDOWN:
    case SDL_JOYBUTTONUP:
      if (e.jbutton.which == id_) {
        const bool down = e.type == SDL_JOYBUTTONDOWN;
        if (down) logRawBinding({Binding::Kind::Button, e.jbutton.button, 0});
        if (customMap_.active()) {
          customMap_.forEachMatch({Binding::Kind::Button, e.jbutton.button, 0},
                                  [&](B b) { controls_.press(b, down); });
        } else if (!controller_) {
          controls_.press(handheldButton(SDL_JoystickName(joystick_), e.jbutton.button), down);
        }
      }
      break;
    case SDL_JOYHATMOTION:
      if (e.jhat.which == id_ && e.jhat.hat < kMaxHats) {
        const uint8_t prev = hats_[e.jhat.hat];
        const uint8_t next = e.jhat.value;
        hats_[e.jhat.hat] = next;
        const uint8_t bits[] = {SDL_HAT_UP, SDL_HAT_DOWN, SDL_HAT_LEFT, SDL_HAT_RIGHT};
        const B buttons[] = {B::Up, B::Down, B::Left, B::Right};
        for (int i = 0; i < 4; ++i) {
          if (!((prev ^ next) & bits[i])) continue;
          const bool down = (next & bits[i]) != 0;
          if (down) logRawBinding({Binding::Kind::Hat, e.jhat.hat, static_cast<int8_t>(bits[i])});
          if (customMap_.active()) {
            customMap_.forEachMatch({Binding::Kind::Hat, e.jhat.hat, static_cast<int8_t>(bits[i])},
                                    [&](B b) { controls_.press(b, down); });
          } else if (!controller_ && e.jhat.hat == 0) {
            controls_.press(buttons[i], down);
          }
        }
      }
      break;
    case SDL_JOYAXISMOTION:
      if (e.jaxis.which == id_) {
        const int8_t prev = axisTracker_.state(e.jaxis.axis);
        const int8_t cur = axisTracker_.update(e.jaxis.axis, e.jaxis.value);
        if (prev != cur) {
          if (cur != 0) logRawBinding({Binding::Kind::Axis, e.jaxis.axis, cur});
          if (customMap_.active()) {
            if (prev != 0) {
              customMap_.forEachMatch({Binding::Kind::Axis, e.jaxis.axis, prev},
                                      [&](B b) { controls_.press(b, false); });
            }
            if (cur != 0) {
              customMap_.forEachMatch({Binding::Kind::Axis, e.jaxis.axis, cur},
                                      [&](B b) { controls_.press(b, true); });
            }
          }
        }
      }
      break;
    case SDL_CONTROLLERBUTTONUP:
    case SDL_CONTROLLERBUTTONDOWN:
      if (controller_ && !customMap_.active() && e.cbutton.which == id_)
        controls_.press(controller(e.cbutton.button), e.type == SDL_CONTROLLERBUTTONDOWN);
      break;
    case SDL_CONTROLLERAXISMOTION:
      if (controller_ && !customMap_.active() && e.caxis.which == id_) {
        if (e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ||
            e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
          if (e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
            const bool touched = e.caxis.value > 2000;
            if (touched || r2Touched_) r2LastMs_ = SDL_GetTicks();
            r2Touched_ = touched;
          }
          controls_.press(e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? B::L2 : B::R2,
                          e.caxis.value > 16000);
        } else if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX ||
                   e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
          const int idx = e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX ? 0 : 1;
          const B neg = idx == 0 ? B::Left : B::Up;
          const B pos = idx == 0 ? B::Right : B::Down;
          const int8_t prev = stickDir_[idx];
          int8_t next = prev;
          if (e.caxis.value > 18000) next = 1;
          else if (e.caxis.value < -18000) next = -1;
          else if (e.caxis.value > -12000 && e.caxis.value < 12000) next = 0;
          if (next != prev) {
            if (prev < 0) controls_.press(neg, false);
            else if (prev > 0) controls_.press(pos, false);
            if (next < 0) controls_.press(neg, true);
            else if (next > 0) controls_.press(pos, true);
            stickDir_[idx] = next;
          }
        }
      }
      break;
    default:
      break;
  }
  return false;
}

}  // namespace brick

#include "hw/input.h"
namespace hw {
void inputBegin() {}
bool inputPoll(InputEvent& out, TickType_t) {
  // The normal event loop is suspended inside a synchronous render/export.
  // Drain just the input queues so SDL_QUIT and device changes reach the main loop.
  SDL_PumpEvents();
  const uint32_t kinds[] = {
      SDL_KEYDOWN,           SDL_KEYUP, SDL_JOYBUTTONDOWN, SDL_JOYBUTTONUP, SDL_CONTROLLERBUTTONDOWN,
      SDL_CONTROLLERBUTTONUP};
  SDL_Event e;
  for (auto type : kinds) {
    while (SDL_PeepEvents(&e, 1, SDL_GETEVENT, type, type) > 0) {
      bool cancel = type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_s || e.key.keysym.sym == SDLK_RETURN);
      const bool customActive = brick::gActiveCustomMap && brick::gActiveCustomMap->active();
      if (type == SDL_JOYBUTTONDOWN) {
        if (customActive) {
          brick::gActiveCustomMap->forEachMatch(
              {brick::Binding::Kind::Button, e.jbutton.button, 0},
              [&](brick::Button button) {
                if (button == brick::Button::X || button == brick::Button::Start) cancel = true;
              });
        } else {
          const char* name = SDL_JoystickName(SDL_JoystickFromInstanceID(e.jbutton.which));
          const auto button = brick::handheldButton(name, e.jbutton.button);
          cancel = button == brick::Button::X || button == brick::Button::Start;
        }
      }
      if (type == SDL_CONTROLLERBUTTONDOWN && !customActive) {
        const auto cancelFace = brick::xboxFaceLayout() ? SDL_CONTROLLER_BUTTON_X : SDL_CONTROLLER_BUTTON_Y;
        cancel = e.cbutton.button == cancelFace || e.cbutton.button == SDL_CONTROLLER_BUTTON_START;
      }
      if (cancel) {
        out = {InputType::EncLong, 0, false};
        return true;
      }
    }
  }
  return false;
}
}  // namespace hw
