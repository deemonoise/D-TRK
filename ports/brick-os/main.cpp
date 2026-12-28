#include "alsa_audio.h"
#include "brick_hw.h"
#include "brick_os_hooks.h"
#include "brick_runtime.h"
#include "evdev_input.h"
#include "os_overlay.h"
#include "ota_update.h"

#include "audio/audio.h"
#include "demos.h"
#include "engine/engine.h"
#include "hw/ble_midi.h"
#include "hw/sdcard.h"
#include "link/rec_client.h"
#include "recorder.h"
#include "storage/project_memory.h"
#include "storage/settings.h"
#include "storage/storage.h"
#include "ui/app.h"
#include "ui/theme.h"
#include "ui_brick_controls.h"

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <unistd.h>

namespace {
volatile sig_atomic_t gSigStop = 0;
void onSignal(int) { gSigStop = 1; }
}  // namespace

int main(int argc, char** argv) {
  // Fast standalone boot splash mode for /sbin/init (e.g. first-boot storage resize progress).
  if (argc >= 3 && std::strcmp(argv[1], "--splash") == 0) {
    LGFX splashLcd;
    if (!splashLcd.begin(true, false, false)) return 1;
    const char* title = argv[2];
    const char* sub = (argc >= 4) ? argv[3] : "";
    const int pct = (argc >= 5) ? std::atoi(argv[4]) : -1;
    splashLcd.drawBootSplash(title, sub, pct);
    return 0;
  }

  std::signal(SIGINT, onSignal);
  std::signal(SIGTERM, onSignal);

  // Default user data location on D-TRK OS (dedicated FAT32 partition mmcblk0p5 mounted at /userdata)
  // and TrimUI Brick audiocodec control device for MIC/LINE capture routing.
  if (!std::getenv("DTRK_DATA")) setenv("DTRK_DATA", "/userdata", 1);
  if (!std::getenv("DTRK_BRICK_ADC")) setenv("DTRK_BRICK_ADC", "/dev/snd/controlC0", 1);

  LGFX lcd;
  if (!lcd.begin(true, false, false)) {
    SDL_Log("D-TRK OS: display init failed");
    return 1;
  }
  lcd.drawBootSplash("D-TRK OS", "STARTING HARDWARE...", 20);

  brickos::BrickHw hw;
  hw.begin();

  auto project = std::make_unique<mt::Project>();
  auto app = std::make_unique<ui::App>();
  if (!storage::reserveProjectMemory() || !hw::sdBegin()) {
    lcd.drawBootSplash("D-TRK OS", "STORAGE ERROR", 0);
    SDL_Log("D-TRK OS: cannot open /userdata storage");
    return 1;
  }

  lcd.drawBootSplash("D-TRK OS", "LOADING PROJECT...", 55);
  bool backup = false;
  storage::Result error = storage::Result::Ok;
  const bool loaded = storage::autoload(*project, &backup, &error);
  if (!loaded) mt::demoBuild(0, *project);

  lcd.drawBootSplash("D-TRK OS", "STARTING AUDIO...", 85);
  const uint32_t tAudio0 = SDL_GetTicks();
  audio::begin(project.get());
  const uint32_t tAudio1 = SDL_GetTicks();
  engine::begin(project.get());
  app->begin(&lcd, project.get());
  const uint32_t tApp1 = SDL_GetTicks();
  SDL_Log("boot timing: audio::begin=%ums app::begin=%ums", tAudio1 - tAudio0, tApp1 - tAudio1);
  engine::post(engine::Cmd::SongEdit, static_cast<uint16_t>(mt::SongOp::Edit));
  if (loaded) {
    int missing = 0;
    bool folderError = storage::pullSamples(*project, &missing, ui::App::syncProgress, app.get()) ==
                       storage::Result::SamplesNotSaved;
    if (missing || backup || folderError)
      app->loadedToast(backup ? "LOADED BACKUP" : nullptr, missing, folderError);
  } else if (error != storage::Result::Ok) {
    app->toast(storage::resultText(error));
  }

  brick::Controls controls(*app, lcd);
  brickos::AlsaAudio audioOut;
  brickos::EvdevInput evdev;
  brickos::OsOverlay osUi(hw, audioOut);

  evdev.begin();
  audioOut.setHeadphones(evdev.headphonePlugged());
  osUi.loadConfig();

  if (!audioOut.begin()) {
    SDL_Log("D-TRK OS: ALSA audio init failed");
    return 1;
  }
  audioOut.setPaused(false);

  // Deferred OS action requests triggered from FILE -> SYSTEM (executed cleanly outside projectMutex).
  std::atomic<bool> reqSleepFlag{false};
  std::atomic<bool> reqPowerOffFlag{false};
  std::atomic<bool> reqUsbDriveFlag{false};
  std::atomic<int> reqUsbMode{-1};     // 0=Host, 2=AudioMidi
  std::atomic<int> reqWifiTarget{-1};  // 0=Off, 1=On
  std::atomic<uint32_t> osStatusSeq{1};

  // Apply physical Fn switch state.
  auto applyFnState = [&](bool on) {
    switch (osUi.fnAction()) {
      case brickos::FnAction::Mute:
        audioOut.setMuted(on);
        break;
      case brickos::FnAction::LedOff:
        if (on) hw.ledsOff();
        break;
      case brickos::FnAction::DimScreen:
        hw.setDimmed(on);
        break;
      case brickos::FnAction::ShiftLock:
        controls.press(brick::Button::Select, on);
        break;
      case brickos::FnAction::PerfLatch:
        controls.reset();
        app->setBrickPerfFnLocked(on);
        break;
    }
    osStatusSeq.fetch_add(1, std::memory_order_relaxed);
  };
  if (evdev.fnSwitchOn()) applyFnState(true);

  // Register native FILE -> SYSTEM hooks so all Brick OS hardware settings live inside D-TRK's own UI.
  {
    auto& hooks = brickos::uiHooks();
    hooks.formatVolume = [&](char* o, int n) {
      if (audioOut.muted()) std::snprintf(o, n, "MUTED (%s)", audioOut.headphones() ? "HP" : "SPK");
      else std::snprintf(o, n, "%d%% (%s)", audioOut.volumePct(), audioOut.headphones() ? "HP" : "SPK");
    };
    hooks.editVolume = [&](int d) {
      audioOut.setMuted(false);
      audioOut.adjustVolume(d * 5);
      osUi.saveConfig();
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
    };

    hooks.formatBrightness = [&](char* o, int n) { std::snprintf(o, n, "%d%%", hw.brightness()); };
    hooks.editBrightness = [&](int d) {
      hw.setBrightness(hw.brightness() + d * 10);
      osUi.saveConfig();
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
    };

    hooks.formatUsbAudio = [&](char* o, int n) {
      std::snprintf(o, n, "%s", hw.usbMode() == brickos::UsbMode::AudioMidi ? "ON" : "OFF");
    };
    hooks.editUsbAudio = [&](int d) {
      const bool curOn = (hw.usbMode() == brickos::UsbMode::AudioMidi);
      const bool nextOn = (d != 0) ? (d > 0) : !curOn;
      reqUsbMode.store(nextOn ? static_cast<int>(brickos::UsbMode::AudioMidi)
                              : static_cast<int>(brickos::UsbMode::Host),
                       std::memory_order_relaxed);
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
    };
    hooks.requestUsbDrive = [&]() { reqUsbDriveFlag.store(true, std::memory_order_relaxed); };

    hooks.formatFnSwitch = [&](char* o, int n) {
      std::snprintf(o, n, "%s", brickos::OsOverlay::fnActionShortName(osUi.fnAction()));
    };
    hooks.editFnSwitch = [&](int d) {
      const int cur = static_cast<int>(osUi.fnAction());
      const int next = (cur + (d >= 0 ? 1 : -1) + 5) % 5;
      osUi.setFnAction(static_cast<brickos::FnAction>(next));
      osUi.saveConfig();
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
    };

    hooks.formatLeds = [&](char* o, int n) {
      std::snprintf(o, n, "%s", brickos::OsOverlay::ledModeShortName(hw.ledMode()));
    };
    hooks.editLeds = [&](int d) {
      const int cur = static_cast<int>(hw.ledMode());
      const int next = (cur + (d >= 0 ? 1 : -1) + 3) % 3;
      hw.setLedMode(static_cast<brickos::LedMode>(next));
      osUi.saveConfig();
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
    };

    hooks.formatLedColor = [&](char* o, int n) {
      std::snprintf(o, n, "%s", brickos::OsOverlay::ledColorShortName(hw.ledColor()));
    };
    hooks.editLedColor = [&](int d) {
      constexpr int kN = static_cast<int>(brickos::LedColor::Count);
      const int cur = static_cast<int>(hw.ledColor());
      const int next = (cur + (d >= 0 ? 1 : -1) + kN) % kN;
      hw.setLedColor(static_cast<brickos::LedColor>(next));
      osUi.saveConfig();
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
    };

    hooks.formatBottomView = [&](char* o, int n) {
      std::snprintf(o, n, "%s", brickos::OsOverlay::bottomViewShortName(osUi.bottomView()));
    };
    hooks.editBottomView = [&](int d) {
      constexpr int kN = static_cast<int>(brickos::BottomView::Count);
      const int cur = static_cast<int>(osUi.bottomView());
      const int next = (cur + (d >= 0 ? 1 : -1) + kN) % kN;
      osUi.setBottomView(static_cast<brickos::BottomView>(next));
      osUi.saveConfig();
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
      app->invalidate();
    };

    hooks.formatWifi = [&](char* o, int n) {
      if (!hw.wifiEnabled()) {
        std::snprintf(o, n, "OFF");
        return;
      }
      const std::string ip = hw.wifiIp();
      if (ip.empty()) {
        std::snprintf(o, n, "%s", hw.hasWifiConfig() ? "CONNECTING..." : "NO NETWORK");
      } else {
        std::snprintf(o, n, "%s", ip.c_str());
      }
    };
    hooks.editWifi = [&](int d) {
      const bool target = (d != 0) ? (d > 0) : !hw.wifiEnabled();
      reqWifiTarget.store(target ? 1 : 0, std::memory_order_relaxed);
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
    };
    hooks.wifiEnabled = [&]() { return hw.wifiEnabled(); };
    hooks.hasWifiConfig = [&]() { return hw.hasWifiConfig(); };
    hooks.wifiCurrentSsid = [&]() { return hw.wifiCurrentSsid(); };
    hooks.wifiIp = [&]() { return hw.wifiIp(); };
    hooks.scanWifi = [&](std::vector<brickos::WifiScanEntry>& out, std::string* err) {
      out.clear();
      std::vector<brickos::WifiNetwork> nets;
      if (!hw.scanWifi(nets, err)) return false;
      out.reserve(nets.size());
      for (const auto& net : nets) {
        out.push_back(brickos::WifiScanEntry{net.ssid, net.rssi, net.secured, net.connected});
      }
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
      return true;
    };
    hooks.connectWifi = [&](const std::string& ssid, const std::string& pass, std::string* err) {
      const bool ok = hw.connectWifi(ssid, pass, err);
      osUi.saveConfig();
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
      return ok;
    };
    hooks.forgetWifi = [&]() {
      hw.forgetWifi();
      osUi.saveConfig();
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
    };

    hooks.formatOsUpdate = [&](char* o, int n) {
      std::snprintf(o, n, "%s", brickos::currentOsVersion());
    };
    hooks.checkOta = [&](brickos::OtaCheckResult& out, std::string* err) {
      brickos::OtaRelease rel;
      if (!brickos::checkLatestOtaRelease(rel, err)) return false;
      out.tag = rel.tag;
      out.sqshUrl = rel.sqshUrl;
      out.sumsUrl = rel.sumsUrl;
      out.sqshSize = rel.sqshSize;
      out.isNewer = brickos::isNewerVersion(rel.tag, brickos::currentOsVersion());
      return true;
    };
    hooks.installOta = [&](const brickos::OtaCheckResult& rel,
                           const std::function<void(uint32_t done, uint32_t total)>& onProgress,
                           std::string* err) {
      brickos::OtaRelease r{rel.tag, rel.sqshUrl, rel.sumsUrl, rel.sqshSize};
      return brickos::downloadAndStageOta(r, onProgress, err);
    };
    hooks.requestReboot = [&]() {
      osUi.saveConfig();
      audioOut.stop();
      hw.reboot();
    };

    hooks.requestSleep = [&]() { reqSleepFlag.store(true, std::memory_order_relaxed); };
    hooks.requestPowerOff = [&]() { reqPowerOffFlag.store(true, std::memory_order_relaxed); };
    hooks.statusSeq = [&]() -> uint32_t { return osStatusSeq.load(std::memory_order_relaxed); };
  }

  brickos::BottomPanelState panelSt{};
  lcd.osChrome = [&](FbCanvas& fb) { osUi.draw(fb, panelSt); };

  bool wantPowerOff = false;
  uint32_t lastWifiPollMs = 0;
  std::string lastWifiIp;

  while (!controls.exiting() && !gSigStop && !wantPowerOff) {
    evdev.poll(
        [&](brick::Button b, bool down) {
          if (osUi.handleButton(b, down)) {
            lcd.presentOsOnly();
            return;
          }
          controls.press(b, down);
        },
        [&](brickos::SysEvent ev, bool state) {
          switch (ev) {
            case brickos::SysEvent::VolumeUp: {
              audioOut.setMuted(false);
              audioOut.adjustVolume(+5);
              osUi.saveConfig();
              char msg[32];
              std::snprintf(msg, sizeof(msg), "%s %d%%", audioOut.headphones() ? "HP" : "SPK", audioOut.volumePct());
              app->toast(msg);
              osStatusSeq.fetch_add(1, std::memory_order_relaxed);
              break;
            }
            case brickos::SysEvent::VolumeDown: {
              audioOut.adjustVolume(-5);
              osUi.saveConfig();
              char msg[32];
              std::snprintf(msg, sizeof(msg), "%s %d%%", audioOut.headphones() ? "HP" : "SPK", audioOut.volumePct());
              app->toast(msg);
              osStatusSeq.fetch_add(1, std::memory_order_relaxed);
              break;
            }
            case brickos::SysEvent::MenuPress:
              // Menu button toggles Live Pattern REC (notes + motion).
              controls.reset();
              app->deckRecord(false);
              break;
            case brickos::SysEvent::F1Press:
              // F1 opens / closes the Audio Recorder from any screen (blocked while Fn PERF lock is active).
              if (!app->brickPerfFnLocked()) {
                controls.reset();
                app->toggleBrickOsRecorder();
              }
              break;
            case brickos::SysEvent::F2Press:
              // F2 opens / closes PERF Pad from any screen (cannot close while Fn PERF lock is active).
              if (!app->brickPerfFnLocked()) {
                controls.reset();
                app->toggleBrickOsPerf();
              }
              break;
            case brickos::SysEvent::JackChanged: {
              audioOut.setHeadphones(state);
              char msg[32];
              std::snprintf(msg, sizeof(msg), "%s %d%%", state ? "HEADPHONES" : "SPEAKER", audioOut.volumePct());
              app->toast(msg);
              osStatusSeq.fetch_add(1, std::memory_order_relaxed);
              break;
            }
            case brickos::SysEvent::FnChanged:
              applyFnState(state);
              if (osUi.fnAction() == brickos::FnAction::Mute) app->toast(state ? "MUTED" : "UNMUTED");
              app->invalidate();
              break;
            case brickos::SysEvent::PowerShort:
              reqSleepFlag.store(true, std::memory_order_relaxed);
              break;
            case brickos::SysEvent::PowerLong:
              reqPowerOffFlag.store(true, std::memory_order_relaxed);
              break;
          }
        });

    // Process deferred USB Host / Audio+MIDI switch cleanly outside projectMutex.
    const int pendingUsb = reqUsbMode.exchange(-1, std::memory_order_relaxed);
    if (pendingUsb >= 0) {
      std::string err;
      if (pendingUsb == static_cast<int>(brickos::UsbMode::AudioMidi)) {
        if (hw.setUsbMode(brickos::UsbMode::AudioMidi, &err)) {
          audioOut.setUsbAudioEnabled(true);
          app->toast("USB AUDIO+MIDI ON");
        } else {
          app->toast(err.empty() ? "USB AUDIO FAILED" : err.c_str());
        }
      } else {
        hw.setUsbMode(brickos::UsbMode::Host);
        audioOut.setUsbAudioEnabled(false);
        app->toast("USB AUDIO+MIDI OFF");
      }
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
      app->invalidate();
    }

    // Process deferred Wi-Fi toggle cleanly outside projectMutex.
    const int pendingWifi = reqWifiTarget.exchange(-1, std::memory_order_relaxed);
    if (pendingWifi >= 0) {
      std::string err;
      const bool on = (pendingWifi == 1);
      if (hw.setWifiEnabled(on, &err)) {
        osUi.saveConfig();
        app->toast(on ? "WI-FI ON" : "WI-FI OFF");
      } else {
        app->toast(err.empty() ? "WI-FI ERROR" : err.c_str());
      }
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
      app->invalidate();
    }

    // Refresh FILE -> SYSTEM Wi-Fi IP once per second while Wi-Fi is enabled.
    const uint32_t now = SDL_GetTicks();
    if (hw.wifiEnabled() && now - lastWifiPollMs >= 1000) {
      lastWifiPollMs = now;
      const std::string ip = hw.wifiIp();
      if (ip != lastWifiIp) {
        lastWifiIp = ip;
        osStatusSeq.fetch_add(1, std::memory_order_relaxed);
      }
    }

    // Process deferred USB Drive mode cleanly outside projectMutex.
    if (reqUsbDriveFlag.exchange(false, std::memory_order_relaxed)) {
      controls.reset();
      engine::post(engine::Cmd::Stop);
      audioOut.setPaused(true);
      if (app->projectDirty()) storage::save(*project, project->name);
      std::string usbErr;
      if (osUi.enterUsbDriveMode(&usbErr)) {
        lcd.presentOsOnly();
        while (osUi.usbDriveModal() && !gSigStop) {
          evdev.poll(
              [&](brick::Button b, bool down) { osUi.handleButton(b, down); },
              [&](brickos::SysEvent ev, bool) {
                if (ev == brickos::SysEvent::PowerLong) {
                  osUi.exitUsbDriveMode();
                  wantPowerOff = true;
                }
              });
          brickos::LedState lst{};
          lst.usbDrive = true;
          hw.updateLeds(lst);
          SDL_Delay(25);
        }
        app->toast("USB DRIVE EJECTED");
      } else {
        app->toast(usbErr.empty() ? "USB DRIVE FAILED" : usbErr.c_str());
      }
      controls.reset();
      reqUsbDriveFlag.store(false, std::memory_order_relaxed);
      audioOut.setPaused(false);
      osStatusSeq.fetch_add(1, std::memory_order_relaxed);
      app->invalidate();
      continue;
    }

    if (reqSleepFlag.exchange(false, std::memory_order_relaxed)) {
      const bool wasPlaying = app->status().playing;
      if (wasPlaying) engine::post(engine::Cmd::Stop);
      audioOut.setPaused(true);
      controls.reset();
      hw.enterSleep();
      audioOut.setPaused(false);
      app->invalidate();
      continue;
    }

    if (reqPowerOffFlag.exchange(false, std::memory_order_relaxed)) {
      wantPowerOff = true;
      break;
    }

    controls.tick();

    // Update 23 RGB LEDs & top visualizer (Scope + Stereo VU + 16-step bar) at 30 FPS.
    const auto& st = app->status();
    const uint8_t patLen = std::max<uint8_t>(1, project->patterns[st.pattern % mt::kPatterns].length);
    panelSt.playing = st.playing;
    panelSt.recording = app->deckRecording();
    panelSt.step = static_cast<uint8_t>(st.pos % 16);
    panelSt.page = static_cast<uint8_t>(st.pos / 16 + 1);
    panelSt.pages = static_cast<uint8_t>((patLen + 15) / 16);
    panelSt.patLen = patLen;

    brickos::LedState lst{};
    lst.playing = st.playing;
    lst.recording = panelSt.recording;
    lst.perfActive = app->perf().heldCount() > 0;
    lst.fnOn = evdev.fnSwitchOn();
    lst.muted = audioOut.muted();
    lst.stepInBar = panelSt.step;
    lst.themeAccentRgb = FbCanvas::from565(ui::kCursor) & 0xFFFFFFu;
    if (!(evdev.fnSwitchOn() && osUi.fnAction() == brickos::FnAction::LedOff)) {
      hw.updateLeds(lst);
    }

    app->tick();
    if (osUi.updateVis(panelSt)) {
      lcd.presentChromeFast();
    }
    SDL_Delay(2);
  }

  // Clean shutdown: save active recording & project if modified.
  engine::post(engine::Cmd::Stop);
  audioOut.setPaused(true);
  osUi.saveConfig();
  if (brick::recording()) {
    mt::link::RecStopRep rep{};
    (void)audio::recStop(rep);
  } else {
    audio::recCancel();
  }
  if ((wantPowerOff || controls.exiting()) && app->projectDirty()) {
    storage::save(*project, project->name);
  }
  hw::ble::end();
  audioOut.stop();
  hw.shutdown();
  if (wantPowerOff || controls.exiting()) hw.powerOff();
  return 0;
}
