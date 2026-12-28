#include "ui_brick_controls.h"
#include "deck_panel.h"
#include "brick_runtime.h"
#include "recorder.h"
#include "output_gain.h"
#include "audio/audio.h"
#include "engine/engine.h"
#include "demos.h"
#include "hw/sdcard.h"
#include "hw/ble_midi.h"
#include "storage/settings.h"
#include "storage/project_memory.h"
#include "storage/storage.h"
#include "link/rec_client.h"
#include "ui/app.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <unistd.h>
#ifdef __SWITCH__
#include <malloc.h>
#include <switch.h>
#endif

namespace {
using B = brick::Button;
#ifdef __SWITCH__
// Native libnx audout backend at Switch's hardware 48 kHz rate on a dedicated core-2 thread.
// Avoids switch-sdl2's audren 44.1 kHz rate/2-buffer glitches by rendering exact 441-frame
// (10.000 ms @ 44.1 kHz) blocks and cubic-Hermite resampling 147:160 to 480 frames (10.000 ms @ 48 kHz).
struct Device {
  static constexpr int kBufCount = 4;
  static constexpr int kOutFrames = 480;   // 10.000 ms @ 48000 Hz (2x Switch 5 ms hardware frames)
  static constexpr int kInFrames = 441;    // 10.000 ms @ 44100 Hz (exact 441/480 = 147/160 ratio)
  static constexpr size_t kDataBytes = kOutFrames * 2 * sizeof(int16_t);
  static constexpr size_t kPageBytes = (kDataBytes + 0xfffu) & ~size_t(0xfffu);

  brick::OutputGain volume;
  AudioOutBuffer bufs_[kBufCount]{};
  std::array<int16_t, (kInFrames + 3) * 2> inBuf_{};
  Thread thread_{};
  std::atomic<bool> running_{false};
  std::atomic<bool> paused_{true};
  bool audoutReady_ = false;
  bool threadStarted_ = false;

  static inline int16_t catmullRom(int16_t s0, int16_t s1, int16_t s2, int16_t s3, float t) {
    const float y0 = static_cast<float>(s0);
    const float y1 = static_cast<float>(s1);
    const float y2 = static_cast<float>(s2);
    const float y3 = static_cast<float>(s3);
    const float a = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
    const float b = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c = -0.5f * y0 + 0.5f * y2;
    const float v = ((a * t + b) * t + c) * t + y1;
    return static_cast<int16_t>(std::clamp(static_cast<int>(std::lround(v)), -32768, 32767));
  }

  void renderBlock(int16_t* out) {
    // Slots [0..2] keep the last 3 stereo frames from the previous block for seamless cubic overlap.
    brick::render(&inBuf_[3 * 2], kInFrames);
    for (int j = 0; j < kOutFrames; ++j) {
      const int num = j * 147;
      const int idx = 1 + (num / 160);
      const float t = static_cast<float>(num % 160) * (1.f / 160.f);
      const int p0 = (idx - 1) * 2;
      const int p1 = idx * 2;
      const int p2 = (idx + 1) * 2;
      const int p3 = (idx + 2) * 2;
      out[j * 2] = catmullRom(inBuf_[p0], inBuf_[p1], inBuf_[p2], inBuf_[p3], t);
      out[j * 2 + 1] = catmullRom(inBuf_[p0 + 1], inBuf_[p1 + 1], inBuf_[p2 + 1], inBuf_[p3 + 1], t);
    }
    // Carry the last 3 stereo frames [441, 442, 443] into [0, 1, 2] for the next block.
    std::memcpy(inBuf_.data(), &inBuf_[kInFrames * 2], 3 * 2 * sizeof(int16_t));
  }

  static void threadMain(void* arg) {
    auto* self = static_cast<Device*>(arg);
    bool primed = false;
    while (self->running_.load(std::memory_order_relaxed)) {
      if (self->paused_.load(std::memory_order_relaxed)) {
        svcSleepThread(5'000'000ULL);
        continue;
      }
      if (!primed) {
        for (int i = 0; i < kBufCount; ++i) {
          self->renderBlock(static_cast<int16_t*>(self->bufs_[i].buffer));
          audoutAppendAudioOutBuffer(&self->bufs_[i]);
        }
        primed = true;
      }
      AudioOutBuffer* released = nullptr;
      u32 count = 0;
      const Result rc = audoutWaitPlayFinish(&released, &count, 50'000'000ULL);
      if (R_SUCCEEDED(rc) && count > 0 && released) {
        self->renderBlock(static_cast<int16_t*>(released->buffer));
        audoutAppendAudioOutBuffer(released);
        while (self->running_.load(std::memory_order_relaxed) && !self->paused_.load(std::memory_order_relaxed)) {
          AudioOutBuffer* extra = nullptr;
          u32 extraCount = 0;
          if (R_FAILED(audoutGetReleasedAudioOutBuffer(&extra, &extraCount)) || extraCount == 0 || !extra) break;
          self->renderBlock(static_cast<int16_t*>(extra->buffer));
          audoutAppendAudioOutBuffer(extra);
        }
      }
    }
  }

  ~Device() {
    running_.store(false, std::memory_order_relaxed);
    if (threadStarted_) {
      threadWaitForExit(&thread_);
      threadClose(&thread_);
      threadStarted_ = false;
    }
    if (audoutReady_) {
      audoutStopAudioOut();
      audoutExit();
      audoutReady_ = false;
    }
    for (auto& b : bufs_) {
      if (b.buffer) {
        free(b.buffer);
        b.buffer = nullptr;
      }
    }
  }

  bool open() {
    if (R_FAILED(audoutInitialize())) {
      SDL_SetError("audoutInitialize failed");
      return false;
    }
    audoutReady_ = true;
    if (R_FAILED(audoutStartAudioOut())) {
      SDL_SetError("audoutStartAudioOut failed");
      return false;
    }
    for (int i = 0; i < kBufCount; ++i) {
      void* mem = memalign(0x1000, kPageBytes);
      if (!mem) {
        SDL_SetError("Audio buffer allocation failed");
        return false;
      }
      std::memset(mem, 0, kPageBytes);
      bufs_[i].next = nullptr;
      bufs_[i].buffer = mem;
      bufs_[i].buffer_size = kPageBytes;
      bufs_[i].data_size = kDataBytes;
      bufs_[i].data_offset = 0;
    }
    inBuf_.fill(0);
    running_.store(true, std::memory_order_relaxed);
    paused_.store(true, std::memory_order_relaxed);
    if (R_FAILED(threadCreate(&thread_, threadMain, this, nullptr, 0x20000, 0x2B, 2))) {
      SDL_SetError("Audio thread creation failed");
      return false;
    }
    if (R_FAILED(threadStart(&thread_))) {
      threadClose(&thread_);
      SDL_SetError("Audio thread start failed");
      return false;
    }
    threadStarted_ = true;
    return true;
  }

  void pause(bool p) { paused_.store(p, std::memory_order_relaxed); }
};
#else
void audioCallback(void* context, Uint8* data, int bytes) {
  auto* samples = reinterpret_cast<int16_t*>(data);
  const int frames = bytes / (2 * sizeof(int16_t));
  brick::render(samples, frames);
  static_cast<brick::OutputGain*>(context)->apply(samples, frames);
}
struct Device {
  brick::OutputGain volume;
  SDL_AudioDeviceID id = 0;
  ~Device() {
    if (id) SDL_CloseAudioDevice(id);
  }
  bool open() {
    if (!volume.open(SDL_getenv("DTRK_VOLUME_FILE"))) {
      SDL_SetError("Unable to map the playback volume control");
      return false;
    }
    SDL_AudioSpec wanted{};
    wanted.freq = audio::kRate;
    wanted.channels = 2;
    wanted.format = AUDIO_S16SYS;
    wanted.samples = 512;
    wanted.callback = audioCallback;
    wanted.userdata = &volume;
    id = SDL_OpenAudioDevice(nullptr, 0, &wanted, nullptr, 0);
    return id != 0;
  }
  void pause(bool p) { SDL_PauseAudioDevice(id, p ? 1 : 0); }
};
#endif
struct Scratch {
  std::filesystem::path path;
  bool open() {
#ifdef __SWITCH__
    return false;
#else
    auto pattern = (std::filesystem::temp_directory_path() / "d-trk-check-XXXXXX").string();
    if (!mkdtemp(pattern.data())) return false;
    path = pattern;
    return setenv("DTRK_DATA", pattern.c_str(), 1) == 0 && SDL_setenv("DTRK_DATA", pattern.c_str(), 1) == 0;
#endif
  }
  ~Scratch() {
    if (!path.empty()) {
      std::error_code ec;
      std::filesystem::remove_all(path, ec);
    }
  }
};
bool checkOutputGain() {
  // Exercise the same live mapping as the playback callback, without changing system volume.
  const char* dataDir = std::getenv("DTRK_DATA");
  if (!dataDir || !*dataDir) return false;
  const auto file = std::filesystem::path(dataDir) / "gain-test.bin";
  std::ofstream writer(file, std::ios::binary);
  auto set = [&](uint32_t left, uint32_t right) {
    uint32_t pair[]{left, right};
    writer.seekp(0);
    writer.write(reinterpret_cast<const char*>(pair), sizeof(pair)).flush();
  };
  set(65536, 65536);
  brick::OutputGain gain;
  if (!writer || !gain.open(file.c_str())) return false;
  const std::array<int16_t, 4> source{20000, -20000, -32768, 32767};
  auto matches = [&](uint32_t left, uint32_t right, std::array<int16_t, 4> expected) {
    set(left, right);
    auto pcm = source;
    gain.apply(pcm.data(), pcm.size() / 2);
    return writer && pcm == expected;
  };
  return matches(65536, 65536, source) && matches(0, 0, {0, 0, 0, 0}) &&
         matches(32768, 131072, {10000, -32768, -16384, 32767});
}
bool checkHandheldInput(brick::Input& input, LGFX& lcd, ui::App& app) {
  struct Mapping {
    const char* name;
    uint8_t a, b, x, y, l1, r1, l2, r2, ignored;
  };
  static constexpr Mapping maps[] = {
      {"TRIMUI Brick Controller", 5, 4, 6, 7, 8, 9, 10, 11, 16},
      {"Anbernic RG35XX-SP Controller", 3, 4, 6, 5, 7, 8, 12, 13, 11},
  };
  for (int i = 0; i < SDL_NumJoysticks(); ++i) {
    const char* name = SDL_JoystickNameForIndex(i);
    if (!name) continue;
    for (const auto& map : maps) {
      if (std::strcmp(name, map.name) != 0) continue;
      auto tapRaw = [&](uint8_t id) {
        SDL_Event event{};
        event.jbutton.which = SDL_JoystickGetDeviceInstanceID(i);
        event.jbutton.button = id;
        event.type = SDL_JOYBUTTONDOWN;
        input.event(event);
        event.type = SDL_JOYBUTTONUP;
        input.event(event);
      };
      tapRaw(map.y);
      if (!app.grid().blocksTabChange() || lcd.overlay || app.menu().isOpen()) return false;
      tapRaw(map.y);
      if (app.grid().blocksTabChange()) return false;
      tapRaw(map.l2);
      if (!app.grid().wantsHDrag()) return false;
      tapRaw(map.r2);
      if (app.grid().wantsHDrag()) return false;
      tapRaw(map.x);
      if (!app.menu().isOpen()) return false;
      SDL_Event hat{};
      hat.jhat.type = SDL_JOYHATMOTION;
      hat.jhat.which = SDL_JoystickGetDeviceInstanceID(i);
      hat.jhat.hat = 0;
      hat.jhat.value = SDL_HAT_DOWN;
      input.event(hat);
      hat.jhat.value = SDL_HAT_CENTERED;
      input.event(hat);
      tapRaw(map.b);
      if (app.menu().isOpen()) return false;
      for (int tab = 0; tab < 3; ++tab) tapRaw(map.r1);
      if (app.tab() != ui::Tab::Mix || app.curTrack() != 0) return false;
      tapRaw(map.x);
      tapRaw(map.a);
      tapRaw(map.ignored);
      if (app.curTrack() != 0) return false;
      tapRaw(map.r2);
      if (app.curTrack() != 1) return false;
      tapRaw(map.l2);
      if (app.curTrack() != 0) return false;
      for (int tab = 0; tab < 3; ++tab) tapRaw(map.l1);
      if (app.tab() != ui::Tab::Grid) return false;
      std::printf("%s: raw buttons, hat, views, menu and mixer tracks OK\n", name);
      return true;
    }
  }
  return true;
}
bool checkButtonRemap(brick::Input& input, LGFX& lcd, ui::App& app) {
  // Exercise interactive wizard capture (hat + buttons + axis + skip), persistence and reset.
  input.startRemap(0);
  if (!input.remapping() || !lcd.overlay) return false;
  app.tick();  // Render the overlay at least once.

  const SDL_JoystickID joyId = SDL_NumJoysticks() > 0 ? SDL_JoystickGetDeviceInstanceID(0) : 0;
  auto sendHat = [&](uint8_t value) {
    SDL_Event ev{};
    ev.type = SDL_JOYHATMOTION;
    ev.jhat.which = joyId;
    ev.jhat.hat = 0;
    ev.jhat.value = value;
    input.event(ev);
    ev.jhat.value = SDL_HAT_CENTERED;
    input.event(ev);
  };
  auto sendButton = [&](uint8_t id) {
    SDL_Event ev{};
    ev.type = SDL_JOYBUTTONDOWN;
    ev.jbutton.which = joyId;
    ev.jbutton.button = id;
    input.event(ev);
    ev.type = SDL_JOYBUTTONUP;
    input.event(ev);
  };
  auto sendAxis = [&](uint8_t axis, int16_t peak) {
    SDL_Event ev{};
    ev.type = SDL_JOYAXISMOTION;
    ev.jaxis.which = joyId;
    ev.jaxis.axis = axis;
    ev.jaxis.value = peak;
    input.event(ev);
    ev.jaxis.value = 0;
    input.event(ev);
  };
  auto sendKey = [&](SDL_Keycode key) {
    SDL_Event ev{};
    ev.type = SDL_KEYDOWN;
    ev.key.keysym.sym = key;
    input.event(ev);
    ev.type = SDL_KEYUP;
    input.event(ev);
  };

  // Up, Down, Left, Right via hat 0.
  sendHat(SDL_HAT_UP);
  sendHat(SDL_HAT_DOWN);
  sendHat(SDL_HAT_LEFT);
  sendHat(SDL_HAT_RIGHT);
  // A, B, X, Y, L1, R1 via raw buttons.
  for (uint8_t b = 0; b < 6; ++b) sendButton(b);
  // L2, R2 via axes.
  sendAxis(2, 30000);
  sendAxis(5, 30000);
  // Skip Select via Tab, bind Start to b9.
  sendKey(SDLK_TAB);
  sendButton(9);

  if (input.remapping() || lcd.overlay || !input.customMap().active()) return false;
  if (input.customMap().get(B::Up) != brick::Binding{brick::Binding::Kind::Hat, 0, SDL_HAT_UP}) return false;
  if (input.customMap().get(B::A) != brick::Binding{brick::Binding::Kind::Button, 0, 0}) return false;
  if (input.customMap().get(B::L2) != brick::Binding{brick::Binding::Kind::Axis, 2, 1}) return false;
  if (input.customMap().get(B::Select).valid()) return false;
  if (input.customMap().get(B::Start) != brick::Binding{brick::Binding::Kind::Button, 9, 0}) return false;

  // Reload from controls.cfg and verify persistence.
  input.reloadMapping();
  if (!input.customMap().active() || input.customMap().mappedCount() != 13) return false;

  // Cancel leaves existing mapping intact.
  input.startRemap(0);
  sendKey(SDLK_ESCAPE);
  if (input.remapping() || lcd.overlay || !input.customMap().active()) return false;

  // Reset deletes controls.cfg and restores built-in defaults.
  input.resetMapping();
  if (input.customMap().active() || std::filesystem::exists(brick::ButtonMap::configPath())) return false;
  std::puts("Button remap wizard, controls.cfg persistence and reset OK");
  return true;
}
bool verify(brick::Controls& controls, ui::App& app, Device& device, LGFX& lcd) {
  auto fail = [](const char* phase) {
    SDL_Log("SELF-TEST failed: %s", phase);
    return false;
  };
  auto& p = app.project();
  auto tap = [&](B b) {
    controls.press(b, true);
    controls.press(b, false);
  };
  auto producesAudio = []() {
    std::array<int16_t, 2048> frames{};
    brick::render(frames.data(), frames.size() / 2);
    return std::any_of(frames.begin(), frames.end(), [](int16_t s) { return s != 0; });
  };
  // Listen to pads in isolation, so note-entry previews cannot mask a silent pad.
  app.setPreview(false);
  for (int i = 0; i < 16; ++i) tap(B::A);
  auto& steps = p.patterns[0].steps[0];
  for (int i = 0; i < 16; ++i)
    if (steps[i].note != 60) {
      std::fprintf(stderr, "Step %d not filled\n", i);
      return false;
    }
  controls.press(B::A, true);
  tap(B::Up);
  controls.press(B::A, false);
  const auto edited = steps[0].note;
  if (edited <= 60 || steps[1].note != 60) return fail("A+Up");
  controls.press(B::Select, true);
  controls.press(B::A, true);
  if (!steps[0].isEmpty()) return fail("Select+A clears on press");
  controls.press(B::Select, false);  // Releasing the modifier first must not reinsert or advance.
  controls.press(B::A, false);
  if (!steps[0].isEmpty() || steps[1].note != 60) return fail("clear release guard");
  controls.press(B::Select, true);
  controls.press(B::B, true);
  controls.press(B::Select, false);
  controls.press(B::B, false);
  if (steps[0].note != edited || steps[1].note != 60) return fail("Select+B restores cleared cell");
  tap(B::Y);
  if (!app.grid().blocksTabChange() || lcd.overlay || app.menu().isOpen()) return fail("Y enters GRID edit");
  controls.press(B::Select, true);
  tap(B::Y);
  controls.press(B::Select, false);
  if (app.grid().blocksTabChange() || steps[0].note != edited) return fail("Select+Y cancels GRID edit");
  tap(B::L2);  // Overview -> Automation.
  if (!app.grid().wantsHDrag()) return fail("L2 wraps GRID to Automation");
  tap(B::R2);  // Automation -> Overview.
  if (app.grid().wantsHDrag()) return fail("R2 wraps GRID to Overview");
  for (int view = 0; view < 3; ++view) tap(B::R2);
  if (!app.grid().wantsHDrag()) return fail("R2 cycles through all GRID views");
  tap(B::X);
  tap(B::L2);
  tap(B::R2);
  if (!app.menu().isOpen() || !app.grid().wantsHDrag()) return fail("view keys leave the GRID menu open");
  tap(B::B);
  tap(B::R2);  // Automation -> Overview.
  tap(B::X);
  tap(B::Up);  // Grid settings is the last item.
  tap(B::Y);
  if (lcd.overlay || !app.menu().isOpen()) return fail("GRID X -> Grid settings");
  tap(B::B);
  if (!app.menu().isOpen()) return fail("return to GRID menu");
  tap(B::B);
  if (app.menu().isOpen()) return fail("close GRID menu");
  controls.press(B::A, true);
  tap(B::Down);
  controls.press(B::A, false);
  if (steps[0].note != 60) return fail("cursor after GRID menu");
  tap(B::R2);  // GRID Detail.
  tap(B::Right);  // NOTE -> VEL.
  auto& velocity = steps[0].vel;
  const int startVelocity = velocity;
  controls.press(B::A, true);
  tap(B::Right);
  if (velocity != startVelocity + 1) return fail("GRID velocity RIGHT +1");
  tap(B::Up);
  if (velocity != startVelocity + 11) return fail("GRID velocity UP +10");
  tap(B::Left);
  if (velocity != startVelocity + 10) return fail("GRID velocity LEFT -1");
  tap(B::Down);
  controls.press(B::A, false);
  if (velocity != startVelocity) return fail("GRID velocity DOWN -10");
  tap(B::L2);  // GRID Overview.
  controls.press(B::Select, true);
  controls.press(B::Start, true);
  controls.press(B::Select, false);
  controls.press(B::Start, false);
  if (engine::status().playing) return fail("Select+Start on empty song leaves transport stopped");
  p.songLen = 1;
  p.song[0] = 0;
  controls.press(B::Select, true);
  controls.press(B::Start, true);
  controls.press(B::Start, false);
  controls.press(B::Select, false);
  if (!engine::status().playing || !engine::status().song) return fail("Select+Start starts SONG playback");
  tap(B::Start);
  p.songLen = 0;
  tap(B::Start);
  if (!engine::status().playing || !producesAudio()) return fail("transport audio");
  app.tick();
  controls.press(B::L2, true);
  controls.press(B::Start, true);
  if (!engine::status().fill) return fail("L2+Start engages Fill");
  controls.press(B::Start, false);
  controls.press(B::L2, false);
  if (engine::status().fill || !engine::status().playing || app.grid().wantsHDrag())
    return fail("Fill release preserves GRID and transport");
  tap(B::Start);
  std::array<mt::Step, 16> expected;
  std::copy_n(steps, expected.size(), expected.begin());
  if (storage::save(p, "BRICKCHECK") != storage::Result::Ok) return fail("save");
  std::fill_n(steps, expected.size(), mt::Step{});
  if (storage::load(p, "BRICKCHECK") != storage::Result::Ok ||
      std::memcmp(expected.data(), steps, sizeof expected) != 0)
    return fail("load");
  app.projectReplaced();
  app.tick();
  tap(B::Start);
  if (!engine::status().playing || !producesAudio()) return fail("reloaded pattern audio");
  const auto before = engine::nowUs();
  device.pause(false);
  tap(B::R1);
  app.tick();
  SDL_Delay(120);
  tap(B::L1);
  app.tick();
  SDL_Delay(120);
  device.pause(true);
  if (engine::nowUs() == before || !engine::status().playing || app.tab() != ui::Tab::Grid)
    return fail("SDL output callback during navigation");
  std::printf("SDL %s output advances while changing screens\n", SDL_GetCurrentAudioDriver());
  engine::post(engine::Cmd::Stop);
  app.tick();
  auto switchScreen = [](brick::Controls& input, B direction) {
    input.press(direction, true);
    input.press(direction, false);
  };
  tap(B::Select);
  if (app.menu().isOpen() || app.tab() != ui::Tab::Grid) return fail("standalone Select");
  auto trackChord = [&](B key) {
    controls.press(B::Select, true);
    tap(key);
    controls.press(B::Select, false);
  };
  const int tabs = static_cast<int>(ui::Tab::Count);
  for (int i = 1; i <= tabs; ++i) {
    switchScreen(controls, B::R1);
    if (app.tab() != static_cast<ui::Tab>(i % tabs)) return fail("next screen");
    if (app.tab() == ui::Tab::Track || app.tab() == ui::Tab::Inst || app.tab() == ui::Tab::Grid) {
      trackChord(B::R2);
      if (app.curTrack() != 1) return fail("Select+R2 track");
      trackChord(B::L2);
      if (app.curTrack() != 0) return fail("Select+L2 track");
    }
    if (app.tab() == ui::Tab::Track) {
      // TRACK has pages: using L2 for Fill must leave the MAIN/Name row active.
      tap(B::Start);
      app.tick();
      controls.press(B::L2, true);
      controls.press(B::Start, true);
      if (!engine::status().fill) return fail("TRACK L2+Start engages Fill");
      controls.press(B::L2, false);
      controls.press(B::Start, false);
      tap(B::Start);
      auto& track = p.tracks[0];
      const std::string label = track.name;
      if (label.size() < 2) return fail("TRACK name fixture");
      tap(B::Y);
      tap(B::Right);
      tap(B::Up);
      if (track.name[0] != label[0] || track.name[1] == label[1]) return fail("Y opens TRACK Name edit");
      tap(B::Down);
      tap(B::Y);
      if (track.name != label) return fail("name letter restores");
      for (int row = 0; row < 3; ++row) tap(B::Down);  // Name -> Volume.
      const int volume = track.vol;
      tap(B::A);
      tap(B::Left);
      if (track.vol != volume - 1 || app.shift()) return fail("tap edit LEFT -1 without Shift");
      tap(B::Up);
      if (track.vol != volume + 9) return fail("tap edit UP +10");
      tap(B::Down);
      tap(B::Right);
      tap(B::A);
      if (track.vol != volume) return fail("tap edit DOWN -10, RIGHT +1");
      controls.press(B::A, true);
      tap(B::Left);
      if (track.vol != volume - 1) return fail("hold edit LEFT -1");
      tap(B::Up);
      if (track.vol != volume + 9) return fail("hold edit UP +10");
      tap(B::Down);
      tap(B::Right);
      controls.press(B::A, false);
      if (track.vol != volume) return fail("hold edit DOWN -10, RIGHT +1");
    }
    if (app.tab() == ui::Tab::Mix) {
      const int master = p.masterVol;
      const int fade = p.xfade;
      const auto first = p.tracks[0];
      tap(B::Down);
      tap(B::Right);
      if (p.masterVol != master - 1 || p.xfade != fade + 1 ||
          p.tracks[0].pan != first.pan || p.tracks[0].vol != first.vol)
        return fail("MIX opens with direct master and crossfader");
      tap(B::Up);
      controls.press(B::Select, true);
      tap(B::Right);
      if (p.xfade != fade + 9) return fail("MAIN coarse crossfader");
      tap(B::Left);
      controls.press(B::Select, false);
      tap(B::Left);
      tap(B::A);
      tap(B::B);
      tap(B::R2);
      if (p.masterVol != master || p.xfade != fade || app.curTrack() != 0 ||
          p.tracks[0].solo != first.solo || p.tracks[0].mute != first.mute)
        return fail("MAIN input leaves track focus and mute/solo alone");
      controls.press(B::Down, true);
      SDL_Delay(360);
      controls.tick();
      if (p.masterVol != master - 2) return fail("MAIN held arrow repeat");
      tap(B::X);
      if (!app.menu().isOpen()) return fail("open MIX mode menu");
      tap(B::A);
      SDL_Delay(80);
      controls.tick();
      controls.press(B::Down, false);
      if (app.menu().isOpen() || p.masterVol != master - 2 || p.xfade != fade ||
          p.tracks[0].vol != first.vol)
        return fail("enter track controls without carried repeat");
      tap(B::X);
      tap(B::A);
      tap(B::Up);
      tap(B::Up);
      tap(B::X);
      tap(B::A);
      tap(B::L2);
      if (app.curTrack() != mt::kTracks - 1) return fail("mixer track wraps");
      tap(B::R2);
      tap(B::R2);
      if (app.curTrack() != 1) return fail("R2 selects next mixer track");
      auto& track = p.tracks[1];
      const auto original = track;
      const auto adjacent = p.tracks[0];
      tap(B::Left);
      tap(B::Down);
      if (track.pan != original.pan - 1 || track.vol != original.vol - 1) return fail("mixer pan and volume");
      tap(B::Right);
      tap(B::Up);
      tap(B::A);
      tap(B::B);
      if (track.pan != original.pan || track.vol != original.vol || track.solo == original.solo ||
          track.mute == original.mute) return fail("mixer restore, solo and mute");
      tap(B::A);
      tap(B::B);
      if (track.solo != original.solo || track.mute != original.mute ||
          p.tracks[0].pan != adjacent.pan || p.tracks[0].vol != adjacent.vol ||
          p.tracks[0].mute != adjacent.mute || p.tracks[0].solo != adjacent.solo) return fail("mixer track isolation");
      tap(B::X);
      if (!app.menu().isOpen()) return fail("mixer X menu");
      controls.press(B::B, true);
      tap(B::Up);
      if (app.tab() != ui::Tab::Mix || !app.menu().isOpen()) return fail("back plus arrow preserves the modal");
      controls.press(B::B, false);
      if (app.menu().isOpen()) return fail("back closes the mixer menu");
      controls.requestQuit();
      if (!app.menu().isOpen()) return fail("mixer quit modal");
      tap(B::R2);
      tap(B::R1);
      tap(B::Down);
      tap(B::B);
      controls.requestQuit();
      tap(B::A);  // Keep editing.
      if (app.menu().isOpen() || controls.exiting() || track.solo != original.solo || app.tab() != ui::Tab::Mix ||
          app.curTrack() != 1 || track.vol != original.vol || track.mute != original.mute)
        return fail("modal intercepts mixer edits");
      tap(B::L2);
      if (app.curTrack() != 0) return fail("L2 selects previous mixer track");
      tap(B::X);
      tap(B::A);
      tap(B::Down);
      if (p.masterVol != master - 1) return fail("X returns to MAIN");
      tap(B::Up);
      tap(B::X);
      tap(B::A);
      tap(B::R1);  // Leave from TRACKS.
      tap(B::L1);
      tap(B::Down);
      if (app.tab() != ui::Tab::Mix || p.masterVol != master - 1) return fail("MIX reopens in MAIN");
      tap(B::Up);
    }
    SDL_Delay(26);
    app.tick();
  }
  controls.press(B::L1, true);
  SDL_Delay(360);
  controls.tick();
  if (app.tab() != ui::Tab::File || app.menu().isOpen()) return fail("one screen per press");
  controls.press(B::L1, false);
  switchScreen(controls, B::R1);
  if (app.tab() != ui::Tab::Grid || app.curTrack() != 0) return fail("wrap to GRID preserves track");
  auto openFile = [&](ui::App& tracker, brick::Controls& input) {
    if (tracker.tab() == ui::Tab::File) switchScreen(input, B::R1);
    switchScreen(input, B::L1);  // GRID -> FILE
    return tracker.tab() == ui::Tab::File && !tracker.menu().isOpen();
  };
  auto openSystemRow = [&](int row) {
    if (!openFile(app, controls)) return false;
    tap(B::R2);  // PROJECTS -> SAMPLES
    tap(B::L2);  // SAMPLES -> PROJECTS
    tap(B::L2);  // PROJECTS -> SYSTEM, first row
    for (int i = 0; i < row; ++i) tap(B::Down);
    tap(B::A);
    controls.tick();
    return true;
  };
  if (!openSystemRow(6) || !lcd.overlay) return fail("FILE touch pointer");
  switchScreen(controls, B::R1);
  if (app.tab() != ui::Tab::Grid || !lcd.overlay) return fail("pointer tab switch");
  tap(B::R2);
  if (lcd.overlay) return fail("exit touch pointer");
  if (!openSystemRow(7) || !app.menu().isOpen()) return fail("FILE Buttons menu");
  tap(B::B);
  if (app.menu().isOpen()) return fail("close Buttons menu");
  if (!openSystemRow(8)) return fail("FILE MIDI devices after Buttons");
  switchScreen(controls, B::R1);
  if (app.tab() != ui::Tab::File) return fail("MIDI devices keeps FILE focus");
  tap(B::B);
  switchScreen(controls, B::R1);
  if (app.tab() != ui::Tab::Grid) return fail("B closes MIDI devices");
  auto quitFromFile = [&](ui::App& tracker, brick::Controls& input, auto& press) {
    if (!openFile(tracker, input)) return false;
    for (int i = 0; i < 6; ++i) press(B::Down);
    press(B::A);
    return true;
  };
  controls.press(B::A, true);
  tap(B::Up);
  controls.press(B::A, false);
  const auto newPitch = steps[0].note;
  if (!app.projectDirty() || newPitch == expected[0].note) return fail("unsaved edit");
  if (!quitFromFile(app, controls, tap) || !app.menu().isOpen() || controls.exiting()) return fail("unsaved exit guard");
  switchScreen(controls, B::R1);
  if (!app.menu().isOpen() || app.tab() != ui::Tab::File) return fail("quit confirmation keeps focus");
  tap(B::A);  // Keep editing is the default.
  if (app.menu().isOpen() || controls.exiting() || !app.projectDirty() || steps[0].note != newPitch)
    return fail("keep editing");
  if (!quitFromFile(app, controls, tap) || !app.menu().isOpen()) return fail("open FILE quit guard again");
  tap(B::B);
  if (app.menu().isOpen() || controls.exiting() || !app.projectDirty()) return fail("cancel FILE quit");
  controls.requestQuit();  // The desktop window-close command uses the same guard.
  if (!app.menu().isOpen() || controls.exiting()) return fail("open window close guard");
  tap(B::B);
  if (app.menu().isOpen() || controls.exiting() || !app.projectDirty()) return fail("cancel window close");
  if (!openFile(app, controls)) return fail("open FILE to save");
  tap(B::A);  // FILE -> PROJECTS -> Save
  if (app.projectDirty() || controls.exiting()) return fail("save before quit");
  auto saved = std::make_unique<mt::Project>();
  if (!storage::autoload(*saved) || saved->patterns[0].steps[0][0].note != newPitch)
    return fail("saved edit on disk");
  if (!quitFromFile(app, controls, tap) || !controls.exiting() || app.menu().isOpen()) return fail("quit saved project");

  // A confirmed exit ends the previous app session. Reopen the saved project for the discard case.
  auto reopened = std::make_unique<ui::App>();
  if (!storage::autoload(p)) return fail("reopen saved project");
  reopened->begin(&lcd, &p);
  brick::Controls discard(*reopened, lcd);
  auto press = [&](B key) {
    discard.press(key, true);
    discard.press(key, false);
  };
  discard.press(B::A, true);
  press(B::Up);
  discard.press(B::A, false);
  if (!reopened->projectDirty() || steps[0].note == newPitch)
    return fail("edit before discard");
  if (!quitFromFile(*reopened, discard, press) || !reopened->menu().isOpen() || discard.exiting())
    return fail("open FILE discard guard");
  press(B::Down);
  press(B::A);
  if (!discard.exiting() || !storage::autoload(*saved) || saved->patterns[0].steps[0][0].note != newPitch)
    return fail("discard preserved saved file");
  std::puts("FILE Quit tracker: keep editing, cancel, save, clean exit and explicit discard OK");
  std::puts("Brick UI: numeric and name axes, GRID clear/undo, 16 steps, transport, save/load, L1/R1 screens, L2/R2 pages/views/tracks, Y encoder click, MIX pan/volume/solo/mute and modal input OK");
  return true;
}
bool detectDeckCanvas(int cliDeck) {
  if (cliDeck > 0) return true;
  if (cliDeck < 0) return false;
  if (const char* env = SDL_getenv("DTRK_DECK"); env && *env) {
    if (std::strcmp(env, "1") == 0) return true;
    if (std::strcmp(env, "0") == 0) return false;
  }
  if (const char* dev = SDL_getenv("DTRK_DEVICE"); dev && std::strcmp(dev, "steamdeck") == 0) return true;
  if (const char* sd = SDL_getenv("SteamDeck"); sd && std::strcmp(sd, "1") == 0) return true;
#ifdef __SWITCH__
  return true;
#else
  return false;
#endif
}
int run(bool test, bool fullscreen, bool headless, bool deckCanvas) {
  Scratch scratch;
  if (test && !scratch.open()) return 1;
  LGFX lcd;
  if (!lcd.begin(fullscreen, headless, !test && deckCanvas)) {
    SDL_Log("Display: %s", SDL_GetError());
    return 1;
  }
  auto project = std::make_unique<mt::Project>();
  auto app = std::make_unique<ui::App>();
  if (!storage::reserveProjectMemory() || !hw::sdBegin()) {
    SDL_Log("Cannot open tracker data");
    return 1;
  }
  bool backup = false;
  storage::Result error = storage::Result::Ok;
  const bool loaded = !test && storage::autoload(*project, &backup, &error);
  if (!loaded) {
    if (test)
      project->reset();
    else
      mt::demoBuild(0, *project);
  }
  audio::begin(project.get());
  engine::begin(project.get());
  app->begin(&lcd, project.get());
  engine::post(engine::Cmd::SongEdit, static_cast<uint16_t>(mt::SongOp::Edit));
  if (loaded) {
    int missing = 0;
    bool folderError = storage::pullSamples(*project, &missing, ui::App::syncProgress, app.get()) ==
                       storage::Result::SamplesNotSaved;
    if (missing || backup || folderError)
      app->loadedToast(backup ? "LOADED BACKUP" : nullptr, missing, folderError);
  } else if (error != storage::Result::Ok)
    app->toast(storage::resultText(error));
  hw::ble::setClock(storage::loadBleClock());
  if (hw::ble::wanted()) hw::ble::begin();
  brick::Controls controls(*app, lcd);
  brick::Input input(controls);
  brick::DeckPanel deck(*app, lcd);
  if (lcd.deckCanvas()) {
    lcd.deckOverlay = [&deck](SDL_Renderer* r, bool panelsVisible) { deck.draw(r, panelsVisible); };
  }
  Device device;
  if (!device.open()) {
    SDL_Log("Audio output: %s", SDL_GetError());
    return 1;
  }
  if (test) {
    if (!checkOutputGain()) {
      SDL_Log("SELF-TEST failed: live playback gain");
      return 1;
    }
    std::puts("Live stereo playback gain: unity, attenuation, mute and boost saturation OK");
    if (!checkHandheldInput(input, lcd, *app)) {
      SDL_Log("SELF-TEST failed: handheld raw controller mapping");
      return 1;
    }
    if (!checkButtonRemap(input, lcd, *app)) {
      SDL_Log("SELF-TEST failed: button remap wizard");
      return 1;
    }
    return verify(controls, *app, device, lcd) ? 0 : 1;
  }
  device.pause(false);
  lcd.enableGamescopeMultitouch();
  const uint32_t touchReassertAt = SDL_GetTicks() + 1500;
  bool touchReasserted = false;
  bool trackerPointerActive = false;
  int64_t trackerPointerId = 0;
  float classicRx = 0.f, classicRy = 0.f;
  bool classicXyActive = false;
  auto handlePointerDown = [&](int64_t id, int lx, int ly) {
    if (lcd.deckCanvas() && deck.pointerDown(id, lx, ly)) return;
    int tx = lx, ty = ly;
    if (!lcd.mapToTracker(lx, ly, tx, ty)) return;
    if (!trackerPointerActive || trackerPointerId == id) {
      trackerPointerActive = true;
      trackerPointerId = id;
      lcd.touch(tx, ty, true);
      app->tick();
    }
  };
  auto handlePointerMove = [&](int64_t id, int lx, int ly, bool pressed) {
    if (lcd.deckCanvas() && deck.pointerMove(id, lx, ly)) return;
    if (trackerPointerActive && trackerPointerId == id) {
      int tx = lx, ty = ly;
      if (!lcd.mapToTracker(lx, ly, tx, ty)) {
        const SDL_Rect r = lcd.trackerRect();
        tx = std::clamp((lx - r.x) * LGFX::width / r.w, 0, LGFX::width - 1);
        ty = std::clamp((ly - r.y) * LGFX::height / r.h, 0, LGFX::height - 1);
      }
      lcd.touch(tx, ty, pressed);
    }
  };
  auto handlePointerUp = [&](int64_t id, int lx, int ly) {
    if (lcd.deckCanvas() && deck.pointerUp(id, lx, ly)) return;
    if (trackerPointerActive && trackerPointerId == id) {
      trackerPointerActive = false;
      int tx = lx, ty = ly;
      if (!lcd.mapToTracker(lx, ly, tx, ty)) {
        const SDL_Rect r = lcd.trackerRect();
        tx = std::clamp((lx - r.x) * LGFX::width / r.w, 0, LGFX::width - 1);
        ty = std::clamp((ly - r.y) * LGFX::height / r.h, 0, LGFX::height - 1);
      }
      lcd.touch(tx, ty, false);
      app->tick();
    }
  };
#ifdef __SWITCH__
  while (!controls.exiting() && appletMainLoop()) {
#else
  while (!controls.exiting()) {
#endif
    SDL_Event e;
    while (!controls.exiting() && SDL_PollEvent(&e)) {
      if (e.type == SDL_KEYDOWN && !e.key.repeat) {
        if (e.key.keysym.sym == SDLK_F11 ||
            (e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT))) {
          lcd.toggleFullscreen();
          app->invalidate();
          continue;
        }
        if (e.key.keysym.sym == SDLK_F10 && lcd.deckCanvas()) {
          deck.releaseAll();
          lcd.setDeckPanels(!lcd.deckPanels());
          app->invalidate();
          continue;
        }
      }
      if (input.remapping() && lcd.deckCanvas() && e.type == SDL_MOUSEBUTTONDOWN &&
          e.button.which != SDL_TOUCH_MOUSEID) {
        int tx = 0, ty = 0;
        if (lcd.mapToTracker(e.button.x, e.button.y, tx, ty)) {
          e.button.x = tx;
          e.button.y = ty;
        }
      }
      if (input.event(e)) continue;
      switch (e.type) {
        case SDL_QUIT:
          controls.requestQuit();
          break;
        case SDL_WINDOWEVENT:
          if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            controls.reset();
            deck.releaseAll();
            if (trackerPointerActive) {
              trackerPointerActive = false;
              lcd.touch(0, 0, false);
            }
          }
          if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
            lcd.enableGamescopeMultitouch();
            app->invalidate();
          }
          if (e.window.event == SDL_WINDOWEVENT_EXPOSED ||
              e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
            app->invalidate();
          }
          break;
        case SDL_FINGERDOWN: {
          int lx = 0, ly = 0;
          if (lcd.windowToLogical(e.tfinger.x, e.tfinger.y, lx, ly))
            handlePointerDown(static_cast<int64_t>(e.tfinger.fingerId), lx, ly);
          break;
        }
        case SDL_FINGERMOTION: {
          int lx = 0, ly = 0;
          if (lcd.windowToLogical(e.tfinger.x, e.tfinger.y, lx, ly))
            handlePointerMove(static_cast<int64_t>(e.tfinger.fingerId), lx, ly, true);
          break;
        }
        case SDL_FINGERUP: {
          int lx = 0, ly = 0;
          lcd.windowToLogical(e.tfinger.x, e.tfinger.y, lx, ly);
          handlePointerUp(static_cast<int64_t>(e.tfinger.fingerId), lx, ly);
          break;
        }
        case SDL_MOUSEBUTTONDOWN:
          if (e.button.which != SDL_TOUCH_MOUSEID && e.button.button == SDL_BUTTON_LEFT &&
              !input.suppressDesktopMouse()) {
            handlePointerDown(brick::DeckPanel::kMouseId, e.button.x, e.button.y);
          }
          break;
        case SDL_MOUSEBUTTONUP:
          if (e.button.which != SDL_TOUCH_MOUSEID && e.button.button == SDL_BUTTON_LEFT) {
            handlePointerUp(brick::DeckPanel::kMouseId, e.button.x, e.button.y);
          }
          break;
        case SDL_MOUSEMOTION:
          if (e.motion.which != SDL_TOUCH_MOUSEID && (e.motion.state & SDL_BUTTON_LMASK) &&
              !input.suppressDesktopMouse()) {
            handlePointerMove(brick::DeckPanel::kMouseId, e.motion.x, e.motion.y, true);
          }
          break;
        case SDL_CONTROLLERAXISMOTION:
          if (!input.remapping() &&
              (e.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTX || e.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTY)) {
            const int axis = (e.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTX) ? 0 : 1;
            if (lcd.deckCanvas() && lcd.deckPanels()) {
              deck.rightStickAxis(axis, e.caxis.value);
            } else if (app->brickXyPadActive()) {
              const float v = std::clamp(static_cast<float>(e.caxis.value) / 32767.f, -1.f, 1.f);
              if (axis == 0) classicRx = v;
              else classicRy = v;
              const float mag = std::hypot(classicRx, classicRy);
              if (!classicXyActive && mag >= 0.20f) {
                classicXyActive = true;
                app->brickXyStick(classicRx, classicRy, true);
              } else if (classicXyActive) {
                if (mag <= 0.14f) {
                  classicXyActive = false;
                  app->brickXyStick(0.f, 0.f, false);
                } else {
                  app->brickXyStick(classicRx, classicRy, true);
                }
              }
            }
          }
          break;
        case SDL_CONTROLLERBUTTONDOWN:
          if (!input.remapping() && e.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSTICK) {
            if (lcd.deckCanvas() && lcd.deckPanels()) {
              deck.rightStickClick();
            } else if (app->brickXyPadActive()) {
              app->brickXyToggleLatch();
            }
          }
          break;
        case SDL_CONTROLLERDEVICEREMOVED:
          deck.releaseAll();
          if (classicXyActive) {
            classicXyActive = false;
            classicRx = classicRy = 0.f;
            app->brickXyStick(0.f, 0.f, false);
          }
          break;
      }
    }
    if (!touchReasserted && SDL_TICKS_PASSED(SDL_GetTicks(), touchReassertAt)) {
      touchReasserted = true;
      lcd.enableGamescopeMultitouch();
    }
    input.tick();
    controls.tick();
    if (lcd.deckCanvas()) deck.sync();
    app->tick();
    SDL_Delay(2);
  }
  deck.releaseAll();
  lcd.deckOverlay = {};
  controls.reset();
  if (brick::recording()) {
    mt::link::RecStopRep rep{};
    if (audio::recStop(rep) != audio::RecResult::Ok) SDL_Log("Saving recording failed");
  } else
    audio::recCancel();
  hw::ble::end();
  return 0;
}
}  // namespace
int main(int argc, char** argv) {
#ifdef __SWITCH__
  psmInitialize();
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#endif
  bool test = false, fullscreen = true;
  int cliDeck = 0;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--self-test")) {
      test = true;
      fullscreen = false;
    } else if (!std::strcmp(argv[i], "--windowed")) {
      fullscreen = false;
    } else if (!std::strcmp(argv[i], "--deck")) {
      cliDeck = 1;
    } else if (!std::strcmp(argv[i], "--no-deck")) {
      cliDeck = -1;
    } else {
      std::fprintf(stderr, "Usage: %s [--windowed] [--deck|--no-deck] [--self-test]\n", argv[0]);
      return 2;
    }
  }
  bool headless = test && !SDL_getenv("SDL_VIDEODRIVER");
  if (test) {
    SDL_setenv("DTRK_MIDI_OUT", "/dev/null", 1);
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 0);
  }
#ifdef __SWITCH__
  Uint32 subsystems = SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER;
#else
  Uint32 subsystems = SDL_INIT_AUDIO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER;
#endif
  if (!headless) subsystems |= SDL_INIT_VIDEO;
  if (SDL_Init(subsystems) != 0) {
    SDL_Log("%s", SDL_GetError());
    return 1;
  }
  int result = run(test, fullscreen, headless, detectDeckCanvas(cliDeck));
  SDL_Quit();
#ifdef __SWITCH__
  psmExit();
#endif
  return result;
}
