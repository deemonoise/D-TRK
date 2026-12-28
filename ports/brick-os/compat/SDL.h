#pragma once
// Minimal zero-SDL compatibility shim for D-TRK OS (TrimUI Brick native fbdev/ALSA/evdev build).
#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <unistd.h>

using Uint8 = uint8_t;
using Uint16 = uint16_t;
using Uint32 = uint32_t;
using Sint16 = int16_t;
using Sint32 = int32_t;
using SDL_JoystickID = int32_t;
using SDL_AudioDeviceID = uint32_t;
using SDL_AudioFormat = uint16_t;
using SDL_Keycode = int32_t;

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;
struct SDL_GameController;
struct SDL_Joystick;
struct SDL_Event {
  uint32_t type = 0;
};

struct SDL_Rect {
  int x = 0, y = 0, w = 0, h = 0;
};

constexpr SDL_AudioFormat AUDIO_S16SYS = 0x8010;
constexpr uint8_t SDL_HAT_CENTERED = 0x00;
constexpr uint8_t SDL_HAT_UP = 0x01;
constexpr uint8_t SDL_HAT_RIGHT = 0x02;
constexpr uint8_t SDL_HAT_DOWN = 0x04;
constexpr uint8_t SDL_HAT_LEFT = 0x08;

using SDL_AudioCallback = void (*)(void* userdata, Uint8* stream, int len);
struct SDL_AudioSpec {
  int freq = 44100;
  SDL_AudioFormat format = AUDIO_S16SYS;
  Uint8 channels = 2;
  Uint16 samples = 512;
  SDL_AudioCallback callback = nullptr;
  void* userdata = nullptr;
};

inline uint32_t SDL_GetTicks() {
  static struct timespec t0 = [] {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts;
  }();
  struct timespec now{};
  clock_gettime(CLOCK_MONOTONIC, &now);
  const int64_t ms = (now.tv_sec - t0.tv_sec) * 1000LL + (now.tv_nsec - t0.tv_nsec) / 1000000LL;
  return static_cast<uint32_t>(ms);
}

inline bool SDL_TICKS_PASSED(uint32_t a, uint32_t b) {
  return static_cast<int32_t>(b - a) <= 0;
}

inline void SDL_Delay(uint32_t ms) {
  usleep(static_cast<useconds_t>(ms) * 1000u);
}

inline uint16_t SDL_SwapBE16(uint16_t v) {
  return __builtin_bswap16(v);
}

inline bool SDL_IntersectRect(const SDL_Rect* a, const SDL_Rect* b, SDL_Rect* out) {
  if (!a || !b || !out) return false;
  const int x0 = std::max(a->x, b->x);
  const int y0 = std::max(a->y, b->y);
  const int x1 = std::min(a->x + a->w, b->x + b->w);
  const int y1 = std::min(a->y + a->h, b->y + b->h);
  if (x1 <= x0 || y1 <= y0) {
    *out = {};
    return false;
  }
  *out = {x0, y0, x1 - x0, y1 - y0};
  return true;
}

inline const char* SDL_getenv(const char* name) { return std::getenv(name); }
inline int SDL_setenv(const char* name, const char* val, int overwrite) { return setenv(name, val, overwrite); }

inline void SDL_Log(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  std::vfprintf(stderr, fmt, ap);
  std::fputc('\n', stderr);
  std::fflush(stderr);
  va_end(ap);
}

// Capture bridge implemented in ports/brick-os/alsa_audio.cpp so ports/common/recorder.cpp works unmodified.
int SDL_GetNumAudioDevices(int iscapture);
const char* SDL_GetAudioDeviceName(int index, int iscapture);
SDL_AudioDeviceID SDL_OpenAudioDevice(const char* device, int iscapture, const SDL_AudioSpec* desired,
                                      SDL_AudioSpec* obtained, int allowed_changes);
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on);
void SDL_CloseAudioDevice(SDL_AudioDeviceID dev);
