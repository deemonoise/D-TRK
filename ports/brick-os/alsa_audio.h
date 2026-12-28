#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <pthread.h>

namespace brickos {

class AlsaAudio {
 public:
  bool begin();
  void stop();
  ~AlsaAudio() { stop(); }

  void setPaused(bool p) { paused_.store(p, std::memory_order_relaxed); }
  bool paused() const { return paused_.load(std::memory_order_relaxed); }

  // Volume 0..100% (remembered separately for Speaker and Headphones) + mute
  int volumePct() const;
  void setVolumePct(int pct);
  void adjustVolume(int delta);
  int speakerVolumePct() const { return spkVolumePct_.load(std::memory_order_relaxed); }
  int headphoneVolumePct() const { return hpVolumePct_.load(std::memory_order_relaxed); }
  void setSpeakerVolumePct(int pct);
  void setHeadphoneVolumePct(int pct);
  bool muted() const { return muted_.load(std::memory_order_relaxed); }
  void setMuted(bool m);

  // Headphones vs internal speaker (driven automatically by SW_HEADPHONE_INSERT)
  bool headphones() const { return headphones_.load(std::memory_order_relaxed); }
  void setHeadphones(bool plugged);

  // Optional simultaneous USB Audio Gadget output (e.g. hw:UAC2Gadget,0 / hw:UAC1Gadget,0)
  void setUsbAudioEnabled(bool on);
  bool usbAudioActive() const { return usbActive_.load(std::memory_order_relaxed); }

  uint32_t xruns() const { return xruns_.load(std::memory_order_relaxed); }

  // Lock-free visual telemetry for live oscilloscope & stereo L/R VU meter (real-time safe).
  static constexpr int kScopeRingSize = 1024;
  void readVis(int16_t* outScope, int n, int& outPeakL, int& outPeakR);

 private:
  static void* threadEntry(void* arg);
  void runLoop();
  void applyMixer();

  pthread_t thread_{};
  bool threadRunning_ = false;
  std::atomic<bool> running_{false};
  std::atomic<bool> paused_{true};
  std::atomic<int> spkVolumePct_{75};
  std::atomic<int> hpVolumePct_{55};
  std::atomic<bool> muted_{false};
  std::atomic<bool> headphones_{false};
  std::atomic<bool> routeDirty_{true};
  std::atomic<bool> mixerDirty_{true};
  std::atomic<bool> usbWanted_{false};
  std::atomic<bool> usbActive_{false};
  std::atomic<uint32_t> xruns_{0};

  std::array<int16_t, kScopeRingSize> scopeRing_{};
  std::atomic<uint32_t> scopeWrite_{0};
  std::atomic<uint16_t> peakL_{0};
  std::atomic<uint16_t> peakR_{0};
  long lastHpAtten_ = -1;
};

}  // namespace brickos
