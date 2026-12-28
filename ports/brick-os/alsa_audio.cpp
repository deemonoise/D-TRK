#include "alsa_audio.h"
#include "audio/audio.h"
#include "brick_runtime.h"
#include "capture_controls.h"
#include <SDL.h>

#include <alsa/asoundlib.h>
#include <sched.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace brickos {
namespace {

constexpr int kRate = audio::kRate;       // 44100 Hz
constexpr snd_pcm_uframes_t kPeriod = 256; // 5.8 ms low-latency period
constexpr unsigned kPeriods = 3;

bool configurePcm(snd_pcm_t* pcm, unsigned& rateOut, snd_pcm_uframes_t periodFrames, unsigned periods) {
  snd_pcm_hw_params_t* hw = nullptr;
  snd_pcm_hw_params_alloca(&hw);
  if (snd_pcm_hw_params_any(pcm, hw) < 0) return false;
  if (snd_pcm_hw_params_set_access(pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED) < 0) return false;
  if (snd_pcm_hw_params_set_format(pcm, hw, SND_PCM_FORMAT_S16_LE) < 0) return false;
  if (snd_pcm_hw_params_set_channels(pcm, hw, 2) < 0) return false;
  unsigned r = rateOut;
  if (snd_pcm_hw_params_set_rate_near(pcm, hw, &r, nullptr) < 0) return false;
  rateOut = r;
  snd_pcm_uframes_t per = periodFrames;
  snd_pcm_hw_params_set_period_size_near(pcm, hw, &per, nullptr);
  snd_pcm_uframes_t buf = per * periods;
  snd_pcm_hw_params_set_buffer_size_near(pcm, hw, &buf);
  if (snd_pcm_hw_params(pcm, hw) < 0) return false;

  snd_pcm_sw_params_t* sw = nullptr;
  snd_pcm_sw_params_alloca(&sw);
  snd_pcm_sw_params_current(pcm, sw);
  snd_pcm_sw_params_set_start_threshold(pcm, sw, per);
  snd_pcm_sw_params(pcm, sw);
  return snd_pcm_prepare(pcm) >= 0;
}

void setMixerInt(snd_ctl_t* ctl, const char* name, long v0, long v1 = -1) {
  snd_ctl_elem_id_t* id = nullptr;
  snd_ctl_elem_value_t* val = nullptr;
  snd_ctl_elem_id_alloca(&id);
  snd_ctl_elem_value_alloca(&val);
  snd_ctl_elem_id_set_interface(id, SND_CTL_ELEM_IFACE_MIXER);
  snd_ctl_elem_id_set_name(id, name);
  snd_ctl_elem_value_set_id(val, id);
  if (snd_ctl_elem_read(ctl, val) < 0) return;
  snd_ctl_elem_value_set_integer(val, 0, v0);
  if (v1 >= 0) snd_ctl_elem_value_set_integer(val, 1, v1);
  snd_ctl_elem_write(ctl, val);
}

void setMixerBool(snd_ctl_t* ctl, const char* name, bool on) {
  snd_ctl_elem_id_t* id = nullptr;
  snd_ctl_elem_value_t* val = nullptr;
  snd_ctl_elem_id_alloca(&id);
  snd_ctl_elem_value_alloca(&val);
  snd_ctl_elem_id_set_interface(id, SND_CTL_ELEM_IFACE_MIXER);
  snd_ctl_elem_id_set_name(id, name);
  snd_ctl_elem_value_set_id(val, id);
  if (snd_ctl_elem_read(ctl, val) < 0) return;
  snd_ctl_elem_value_set_boolean(val, 0, on ? 1 : 0);
  snd_ctl_elem_write(ctl, val);
}

// Find optional USB Audio Gadget playback ALSA card (f_uac2 / f_uac1) if kernel module is active.
snd_pcm_t* openUsbGadgetPlayback(unsigned& gadgetRate) {
  // Check /proc/asound/cards first so libasound doesn't spam stderr when UAC gadget isn't active.
  std::string cardsText;
  if (FILE* f = std::fopen("/proc/asound/cards", "r")) {
    char buf[512];
    size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
    buf[n] = '\0';
    cardsText = buf;
    std::fclose(f);
  }
  if (cardsText.find("UAC2") == std::string::npos && cardsText.find("UAC1") == std::string::npos) {
    return nullptr;
  }

  static constexpr const char* kCandidates[] = {"hw:UAC2Gadget,0", "hw:UAC2_Gadget,0", "hw:UAC1Gadget,0",
                                                "hw:UAC1_Gadget,0", "hw:1,0", "hw:2,0"};
  for (const char* dev : kCandidates) {
    snd_pcm_t* p = nullptr;
    if (snd_pcm_open(&p, dev, SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK) == 0) {
      // Check card name so we don't accidentally open an unrelated card unless it's UAC gadget.
      snd_pcm_info_t* info = nullptr;
      snd_pcm_info_alloca(&info);
      if (snd_pcm_info(p, info) == 0) {
        const char* id = snd_pcm_info_get_id(info);
        const char* name = snd_pcm_info_get_name(info);
        const bool isUac = (id && (std::strstr(id, "UAC") || std::strstr(id, "uac"))) ||
                           (name && (std::strstr(name, "UAC") || std::strstr(name, "uac")));
        if ((std::strcmp(dev, "hw:1,0") == 0 || std::strcmp(dev, "hw:2,0") == 0) && !isUac) {
          snd_pcm_close(p);
          continue;
        }
      }
      unsigned rate = kRate;  // Prefer exact 44100 Hz native D-TRK rate (falls back to 48000 via near)
      if (configurePcm(p, rate, 256, 4)) {
        gadgetRate = rate;
        SDL_Log("alsa_audio: USB Audio Gadget active on %s (%u Hz)", dev, rate);
        return p;
      }
      snd_pcm_close(p);
    }
  }
  return nullptr;
}

}  // namespace

bool AlsaAudio::begin() {
  if (threadRunning_) return true;
  running_.store(true, std::memory_order_relaxed);
  paused_.store(true, std::memory_order_relaxed);
  mixerDirty_.store(true, std::memory_order_relaxed);
  applyMixer();
  if (pthread_create(&thread_, nullptr, threadEntry, this) != 0) {
    running_.store(false, std::memory_order_relaxed);
    return false;
  }
  threadRunning_ = true;
  return true;
}

void AlsaAudio::stop() {
  if (!threadRunning_) return;
  running_.store(false, std::memory_order_relaxed);
  pthread_join(thread_, nullptr);
  threadRunning_ = false;
}

int AlsaAudio::volumePct() const {
  return headphones() ? hpVolumePct_.load(std::memory_order_relaxed) : spkVolumePct_.load(std::memory_order_relaxed);
}

void AlsaAudio::setVolumePct(int pct) {
  const int v = std::clamp(pct, 0, 100);
  if (headphones()) hpVolumePct_.store(v, std::memory_order_relaxed);
  else spkVolumePct_.store(v, std::memory_order_relaxed);
  mixerDirty_.store(true, std::memory_order_relaxed);
}

void AlsaAudio::setSpeakerVolumePct(int pct) {
  spkVolumePct_.store(std::clamp(pct, 0, 100), std::memory_order_relaxed);
  if (!headphones()) mixerDirty_.store(true, std::memory_order_relaxed);
}

void AlsaAudio::setHeadphoneVolumePct(int pct) {
  hpVolumePct_.store(std::clamp(pct, 0, 100), std::memory_order_relaxed);
  if (headphones()) mixerDirty_.store(true, std::memory_order_relaxed);
}

void AlsaAudio::adjustVolume(int delta) {
  setVolumePct(volumePct() + delta);
}

void AlsaAudio::setMuted(bool m) {
  muted_.store(m, std::memory_order_relaxed);
}

void AlsaAudio::setHeadphones(bool plugged) {
  if (headphones_.exchange(plugged, std::memory_order_relaxed) != plugged) {
    routeDirty_.store(true, std::memory_order_relaxed);
    mixerDirty_.store(true, std::memory_order_relaxed);
  }
}

void AlsaAudio::setUsbAudioEnabled(bool on) {
  usbWanted_.store(on, std::memory_order_relaxed);
}

void AlsaAudio::readVis(int16_t* outScope, int n, int& outPeakL, int& outPeakR) {
  outPeakL = static_cast<int>(peakL_.exchange(0, std::memory_order_relaxed));
  outPeakR = static_cast<int>(peakR_.exchange(0, std::memory_order_relaxed));
  if (!outScope || n <= 0) return;

  const uint32_t w = scopeWrite_.load(std::memory_order_acquire);
  const int count = std::min(n, kScopeRingSize);
  // Copy the latest kScopeRingSize samples chronologically.
  int16_t tmp[kScopeRingSize];
  const uint32_t start = w - static_cast<uint32_t>(kScopeRingSize);
  for (int i = 0; i < kScopeRingSize; ++i) {
    tmp[i] = scopeRing_[(start + static_cast<uint32_t>(i)) & (kScopeRingSize - 1)];
  }
  // Find a rising zero-crossing trigger in the search window so tonal waveforms stay rock-steady.
  const int searchEnd = std::max(1, kScopeRingSize - count);
  int trig = searchEnd - 1;
  for (int i = 1; i < searchEnd; ++i) {
    if (tmp[i - 1] < 0 && tmp[i] >= 0) {
      trig = i;
      break;
    }
  }
  for (int i = 0; i < count; ++i) outScope[i] = tmp[trig + i];
  for (int i = count; i < n; ++i) outScope[i] = 0;
}

void AlsaAudio::applyMixer() {
  snd_ctl_t* ctl = nullptr;
  if (snd_ctl_open(&ctl, "hw:0", 0) < 0) return;

  const bool hp = headphones_.load(std::memory_order_relaxed);
  const int pct = hp ? hpVolumePct_.load(std::memory_order_relaxed) : spkVolumePct_.load(std::memory_order_relaxed);

  // Compute hybrid analog/digital gain staging:
  // On Allwinner sun50iw10-codec, SUNXI_DAC_REG[30:28] ("Headphone Volume") is an inverted 6 dB/step
  // analog attenuator (0 = 0 dB .. 7 = -42 dB) shared by headphones and the speaker amp, while
  // "DAC volume" is a 0.75 dB/step digital gain (160 = 0 dB). Using the analog attenuator for coarse
  // 6 dB steps keeps the DAC near full scale (-6..0 dB) and attenuates DAC/dither noise along with
  // the signal, eliminating audible noise tails in sensitive headphones at low listening volumes.
  long hpAtten = 7;
  long dac = 0;
  if (pct > 0) {
    // Headphones: clean 0 dB unity ceiling.
    // Built-in micro-speakers: allow +9 dB top ceiling (DAC=172).
    const float maxDb = hp ? 0.f : 9.f;
    const float norm = static_cast<float>(pct) / 100.f;
    const float db = maxDb - 48.f * (1.f - std::pow(norm, 0.45f));
    if (db <= 0.f) {
      hpAtten = std::clamp<long>(static_cast<long>(std::floor(-db / 6.f)), 0, 7);
      const float remDb = db + static_cast<float>(hpAtten) * 6.f;
      dac = std::clamp<long>(std::lround(160.f + remDb / 0.75f), 0, 160);
    } else {
      hpAtten = 0;
      dac = std::clamp<long>(std::lround(160.f + db / 0.75f), 160, 172);
    }
  }

  // SUNXI-CODEC mixer routing on TrimUI Brick (verified via amixer -c 0 contents):
  // IMPORTANT: On sun50iw10codec ASoC DAPM, turning OFF both Headphone Switch and HpSpeaker Switch
  // while PCM hw:0,0 is streaming powers down the DAC path and stalls snd_pcm_writei!
  // So we ALWAYS keep the active route enabled (enabling the new route BEFORE disabling the old one)
  // and handle Mute cleanly in software inside runLoop() without touching DAPM switches.
  if (routeDirty_.exchange(false, std::memory_order_relaxed)) {
    // Apply target attenuation BEFORE enabling the new output route so jack plug-in never blasts.
    setMixerInt(ctl, "digital volume", 0);
    setMixerInt(ctl, "LINEOUT volume", 31);
    setMixerInt(ctl, "Headphone Volume", hpAtten);
    setMixerInt(ctl, "DAC volume", dac, dac);
    lastHpAtten_ = hpAtten;
    if (hp) {
      setMixerBool(ctl, "Headphone Switch", true);
      setMixerBool(ctl, "HpSpeaker Switch", false);
    } else {
      setMixerBool(ctl, "HpSpeaker Switch", true);
      setMixerBool(ctl, "Headphone Switch", false);
    }
    setMixerBool(ctl, "LINEOUT Switch", false);
  } else if (hpAtten != lastHpAtten_) {
    // Order analog vs digital updates so crossing a 6 dB boundary never causes a transient loud spike:
    // more analog attenuation -> apply Headphone Volume first; less -> lower DAC volume first.
    if (hpAtten > lastHpAtten_) {
      setMixerInt(ctl, "Headphone Volume", hpAtten);
      setMixerInt(ctl, "DAC volume", dac, dac);
    } else {
      setMixerInt(ctl, "DAC volume", dac, dac);
      setMixerInt(ctl, "Headphone Volume", hpAtten);
    }
    lastHpAtten_ = hpAtten;
  } else {
    setMixerInt(ctl, "DAC volume", dac, dac);
  }
  snd_ctl_close(ctl);
}

void* AlsaAudio::threadEntry(void* arg) {
  // Elevate audio thread to real-time SCHED_FIFO on core 2/3 for ultra-low jitter.
  struct sched_param sp{};
  sp.sched_priority = 80;
  if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != 0) {
    SDL_Log("alsa_audio: SCHED_FIFO unavailable (continuing at normal priority)");
  }
  cpu_set_t mask;
  CPU_ZERO(&mask);
  CPU_SET(2, &mask);
  CPU_SET(3, &mask);
  pthread_setaffinity_np(pthread_self(), sizeof(mask), &mask);

  static_cast<AlsaAudio*>(arg)->runLoop();
  return nullptr;
}

void AlsaAudio::runLoop() {
  snd_pcm_t* pcm = nullptr;
  unsigned rate = kRate;
  for (int tries = 0; tries < 20 && running_.load(std::memory_order_relaxed); ++tries) {
    if (snd_pcm_open(&pcm, "hw:0,0", SND_PCM_STREAM_PLAYBACK, 0) == 0) {
      if (configurePcm(pcm, rate, kPeriod, kPeriods)) break;
      snd_pcm_close(pcm);
      pcm = nullptr;
    }
    usleep(50000);
  }
  if (!pcm) {
    SDL_Log("alsa_audio: failed to open hw:0,0");
    return;
  }
  SDL_Log("alsa_audio: opened hw:0,0 (%u Hz, period=%lu, periods=%u)", rate, static_cast<unsigned long>(kPeriod),
          kPeriods);

  snd_pcm_t* usbPcm = nullptr;
  unsigned usbRate = 48000;
  uint32_t lastUsbTryMs = 0;

  std::array<int16_t, kPeriod * 2> buf{};
  std::array<int16_t, 512 * 2> usbBuf{};
  double usbPhase = 0.0;
  int16_t prevL = 0, prevR = 0;

  while (running_.load(std::memory_order_relaxed)) {
    if (mixerDirty_.exchange(false, std::memory_order_relaxed)) {
      applyMixer();
    }

    // Manage optional USB Audio Gadget secondary stream.
    const bool wantUsb = usbWanted_.load(std::memory_order_relaxed);
    if (wantUsb && !usbPcm) {
      const uint32_t now = SDL_GetTicks();
      if (now - lastUsbTryMs >= 1000) {
        lastUsbTryMs = now;
        usbPcm = openUsbGadgetPlayback(usbRate);
        usbActive_.store(usbPcm != nullptr, std::memory_order_relaxed);
        usbPhase = 0.0;
      }
    } else if (!wantUsb && usbPcm) {
      snd_pcm_close(usbPcm);
      usbPcm = nullptr;
      usbActive_.store(false, std::memory_order_relaxed);
    }

    if (paused_.load(std::memory_order_relaxed)) {
      buf.fill(0);
    } else {
      brick::render(buf.data(), static_cast<int>(kPeriod));
      if (muted_.load(std::memory_order_relaxed)) buf.fill(0);
    }

    // Feed lock-free oscilloscope ring & stereo L/R peak meters (~2 us, zero locks).
    {
      uint16_t pL = 0, pR = 0;
      uint32_t sw = scopeWrite_.load(std::memory_order_relaxed);
      for (snd_pcm_uframes_t i = 0; i < kPeriod; ++i) {
        const int32_t l = buf[i * 2];
        const int32_t r = buf[i * 2 + 1];
        const uint16_t al = static_cast<uint16_t>(l < 0 ? -l : l);
        const uint16_t ar = static_cast<uint16_t>(r < 0 ? -r : r);
        if (al > pL) pL = al;
        if (ar > pR) pR = ar;
        scopeRing_[sw & (kScopeRingSize - 1)] = static_cast<int16_t>((l + r) >> 1);
        ++sw;
      }
      scopeWrite_.store(sw, std::memory_order_release);
      uint16_t curL = peakL_.load(std::memory_order_relaxed);
      while (pL > curL && !peakL_.compare_exchange_weak(curL, pL, std::memory_order_relaxed)) {}
      uint16_t curR = peakR_.load(std::memory_order_relaxed);
      while (pR > curR && !peakR_.compare_exchange_weak(curR, pR, std::memory_order_relaxed)) {}
    }

    // Feed local hardware codec (blocking paced at exact 44.1 kHz).
    const int16_t* p = buf.data();
    snd_pcm_uframes_t left = kPeriod;
    while (left > 0 && running_.load(std::memory_order_relaxed)) {
      snd_pcm_sframes_t written = snd_pcm_writei(pcm, p, left);
      if (written == -EPIPE) {
        xruns_.fetch_add(1, std::memory_order_relaxed);
        snd_pcm_prepare(pcm);
        continue;
      }
      if (written == -ESTRPIPE) {
        while (snd_pcm_resume(pcm) == -EAGAIN && running_.load(std::memory_order_relaxed)) usleep(10000);
        snd_pcm_prepare(pcm);
        continue;
      }
      if (written < 0) {
        snd_pcm_recover(pcm, static_cast<int>(written), 1);
        break;
      }
      p += written * 2;
      left -= static_cast<snd_pcm_uframes_t>(written);
    }

    // Non-blocking mirror to USB Audio Gadget (44.1 -> usbRate linear resample when connected).
    if (usbPcm) {
      int outN = 0;
      if (usbRate == kRate) {
        outN = static_cast<int>(kPeriod);
        std::memcpy(usbBuf.data(), buf.data(), kPeriod * 2 * sizeof(int16_t));
      } else {
        const double step = static_cast<double>(kRate) / static_cast<double>(usbRate);
        while (usbPhase < static_cast<double>(kPeriod) && outN < 512) {
          const int i = static_cast<int>(std::floor(usbPhase));
          const float frac = static_cast<float>(usbPhase - static_cast<double>(i));
          const int16_t l0 = (i <= 0) ? prevL : buf[(i - 1) * 2];
          const int16_t r0 = (i <= 0) ? prevR : buf[(i - 1) * 2 + 1];
          const int16_t l1 = buf[std::min(i, static_cast<int>(kPeriod) - 1) * 2];
          const int16_t r1 = buf[std::min(i, static_cast<int>(kPeriod) - 1) * 2 + 1];
          usbBuf[outN * 2] = static_cast<int16_t>(l0 + (l1 - l0) * frac);
          usbBuf[outN * 2 + 1] = static_cast<int16_t>(r0 + (r1 - r0) * frac);
          ++outN;
          usbPhase += step;
        }
        usbPhase -= static_cast<double>(kPeriod);
        prevL = buf[(kPeriod - 1) * 2];
        prevR = buf[(kPeriod - 1) * 2 + 1];
      }
      snd_pcm_sframes_t wr = snd_pcm_writei(usbPcm, usbBuf.data(), static_cast<snd_pcm_uframes_t>(outN));
      if (wr == -EPIPE) snd_pcm_prepare(usbPcm);
      else if (wr == -ENODEV) {
        snd_pcm_close(usbPcm);
        usbPcm = nullptr;
        usbActive_.store(false, std::memory_order_relaxed);
      }
    }
  }

  if (usbPcm) snd_pcm_close(usbPcm);
  snd_pcm_close(pcm);
}

}  // namespace brickos

// --- Direct ALSA Capture bridge for ports/common/recorder.cpp ---
namespace {
struct CaptureState {
  snd_pcm_t* pcm = nullptr;
  pthread_t thread{};
  bool started = false;
  std::atomic<bool> running{false};
  std::atomic<bool> paused{true};
  SDL_AudioSpec spec{};
  unsigned hwRate = 44100;
  unsigned hwChannels = 2;
};
CaptureState gCap;

bool isGadgetCard(int cardNum) {
  FILE* f = std::fopen("/proc/asound/cards", "r");
  if (!f) return false;
  char line[256];
  bool gadget = false;
  while (std::fgets(line, sizeof(line), f)) {
    int num = -1;
    if (std::sscanf(line, " %d [", &num) == 1 && num == cardNum) {
      if (std::strstr(line, "UAC2") || std::strstr(line, "UAC1") || std::strstr(line, "Gadget") ||
          std::strstr(line, "audiocodec")) {
        gadget = true;
      }
      break;
    }
  }
  std::fclose(f);
  return gadget;
}

std::string probeExternalUsbCapture() {
  FILE* f = std::fopen("/proc/asound/pcm", "r");
  if (!f) return "";
  char line[256];
  std::string found;
  while (std::fgets(line, sizeof(line), f)) {
    if (!std::strstr(line, "capture")) continue;
    int card = -1, dev = -1;
    if (std::sscanf(line, "%d-%d:", &card, &dev) == 2 && card > 0 && dev >= 0) {
      if (std::strstr(line, "UAC2") || std::strstr(line, "UAC1") || std::strstr(line, "Gadget")) continue;
      if (isGadgetCard(card)) continue;
      char buf[32];
      std::snprintf(buf, sizeof(buf), "hw:%d,%d", card, dev);
      found = buf;
      break;
    }
  }
  std::fclose(f);
  return found;
}

void* captureThread(void*) {
  const int frames = gCap.spec.samples ? gCap.spec.samples : 512;
  const unsigned hwCh = gCap.hwChannels ? gCap.hwChannels : 2;
  const unsigned targetRate = gCap.spec.freq > 0 ? static_cast<unsigned>(gCap.spec.freq) : 44100u;
  const unsigned srcRate = gCap.hwRate > 0 ? gCap.hwRate : targetRate;
  std::vector<int16_t> rawBuf(static_cast<size_t>(frames) * hwCh);
  std::vector<int16_t> stereoBuf(static_cast<size_t>(frames) * 2);
  std::vector<int16_t> resampBuf(static_cast<size_t>(frames + 128) * 2);
  double phase = 0.0;
  int16_t prevL = 0, prevR = 0;

  while (gCap.running.load(std::memory_order_relaxed)) {
    if (gCap.paused.load(std::memory_order_relaxed)) {
      usleep(5000);
      continue;
    }
    if (snd_pcm_state(gCap.pcm) == SND_PCM_STATE_PREPARED) {
      snd_pcm_start(gCap.pcm);
    }
    // Poll with short 40 ms timeout so SDL_CloseAudioDevice never stalls on pthread_join.
    const int wr = snd_pcm_wait(gCap.pcm, 40);
    if (wr == 0) continue;
    if (wr < 0) {
      if (wr == -EPIPE || wr == -ESTRPIPE) snd_pcm_prepare(gCap.pcm);
      else snd_pcm_recover(gCap.pcm, wr, 1);
      continue;
    }
    snd_pcm_sframes_t n = snd_pcm_readi(gCap.pcm, rawBuf.data(), static_cast<snd_pcm_uframes_t>(frames));
    if (n == -EAGAIN) continue;
    if (n == -EPIPE || n == -ESTRPIPE) {
      snd_pcm_prepare(gCap.pcm);
      continue;
    }
    if (n > 0 && gCap.spec.callback) {
      const int nFrames = static_cast<int>(n);
      const int16_t* stPtr = rawBuf.data();
      if (hwCh == 1) {
        for (int i = 0; i < nFrames; ++i) {
          stereoBuf[i * 2] = rawBuf[i];
          stereoBuf[i * 2 + 1] = rawBuf[i];
        }
        stPtr = stereoBuf.data();
      }
      if (srcRate == targetRate) {
        gCap.spec.callback(gCap.spec.userdata, reinterpret_cast<Uint8*>(const_cast<int16_t*>(stPtr)), nFrames * 4);
      } else {
        // Linear resample from USB audio interface native rate (e.g. 48 kHz) to 44.1 kHz.
        const double step = static_cast<double>(srcRate) / static_cast<double>(targetRate);
        int outN = 0;
        const int maxOut = static_cast<int>(resampBuf.size() / 2);
        while (phase < static_cast<double>(nFrames) && outN < maxOut) {
          const int idx = static_cast<int>(std::floor(phase));
          const float frac = static_cast<float>(phase - static_cast<double>(idx));
          const int16_t l0 = (idx <= 0) ? prevL : stPtr[(idx - 1) * 2];
          const int16_t r0 = (idx <= 0) ? prevR : stPtr[(idx - 1) * 2 + 1];
          const int16_t l1 = stPtr[std::min(idx, nFrames - 1) * 2];
          const int16_t r1 = stPtr[std::min(idx, nFrames - 1) * 2 + 1];
          resampBuf[outN * 2] = static_cast<int16_t>(l0 + (l1 - l0) * frac);
          resampBuf[outN * 2 + 1] = static_cast<int16_t>(r0 + (r1 - r0) * frac);
          ++outN;
          phase += step;
        }
        phase -= static_cast<double>(nFrames);
        prevL = stPtr[(nFrames - 1) * 2];
        prevR = stPtr[(nFrames - 1) * 2 + 1];
        if (outN > 0) {
          gCap.spec.callback(gCap.spec.userdata, reinterpret_cast<Uint8*>(resampBuf.data()), outN * 4);
        }
      }
    } else if (n < 0) {
      snd_pcm_recover(gCap.pcm, static_cast<int>(n), 1);
      usleep(5000);
    }
  }
  return nullptr;
}
}  // namespace

namespace brick {
const char* externalLineCaptureDevice() {
  static std::string cached;
  static uint32_t lastCheckMs = 0;
  const uint32_t now = SDL_GetTicks();
  if (lastCheckMs == 0 || now - lastCheckMs >= 500) {
    lastCheckMs = now;
    cached = probeExternalUsbCapture();
  }
  return cached.empty() ? nullptr : cached.c_str();
}

bool hasExternalLineInput() {
  return externalLineCaptureDevice() != nullptr;
}
}  // namespace brick

int SDL_GetNumAudioDevices(int iscapture) {
  if (!iscapture) return 1;
  return brick::hasExternalLineInput() ? 2 : 1;
}
const char* SDL_GetAudioDeviceName(int index, int iscapture) {
  if (!iscapture) return index == 0 ? "hw:0,0" : nullptr;
  if (index == 0) return "hw:0,0";
  if (index == 1) return brick::externalLineCaptureDevice();
  return nullptr;
}

SDL_AudioDeviceID SDL_OpenAudioDevice(const char* device, int iscapture, const SDL_AudioSpec* desired,
                                      SDL_AudioSpec* obtained, int) {
  if (!iscapture || !desired || gCap.pcm) return 0;
  const char* dev = (device && *device) ? device : "hw:0,0";
  if (snd_pcm_open(&gCap.pcm, dev, SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK) < 0) {
    gCap.pcm = nullptr;
    return 0;
  }
  unsigned rate = desired->freq > 0 ? static_cast<unsigned>(desired->freq) : 44100u;
  unsigned channels = 2;
  snd_pcm_hw_params_t* hw = nullptr;
  snd_pcm_hw_params_alloca(&hw);
  snd_pcm_hw_params_any(gCap.pcm, hw);
  snd_pcm_hw_params_set_access(gCap.pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED);
  snd_pcm_hw_params_set_format(gCap.pcm, hw, SND_PCM_FORMAT_S16_LE);
  if (snd_pcm_hw_params_set_channels(gCap.pcm, hw, channels) < 0) {
    channels = 1;
    if (snd_pcm_hw_params_set_channels(gCap.pcm, hw, channels) < 0) {
      snd_pcm_close(gCap.pcm);
      gCap.pcm = nullptr;
      return 0;
    }
  }
  snd_pcm_hw_params_set_rate_near(gCap.pcm, hw, &rate, nullptr);
  snd_pcm_uframes_t per = desired->samples ? desired->samples : 512;
  snd_pcm_hw_params_set_period_size_near(gCap.pcm, hw, &per, nullptr);
  snd_pcm_uframes_t bufFrames = per * 4;
  snd_pcm_hw_params_set_buffer_size_near(gCap.pcm, hw, &bufFrames);
  if (snd_pcm_hw_params(gCap.pcm, hw) < 0 || snd_pcm_prepare(gCap.pcm) < 0) {
    snd_pcm_close(gCap.pcm);
    gCap.pcm = nullptr;
    return 0;
  }
  gCap.spec = *desired;
  gCap.spec.freq = desired->freq > 0 ? desired->freq : 44100;
  gCap.spec.samples = static_cast<uint16_t>(per);
  gCap.hwRate = rate;
  gCap.hwChannels = channels;
  if (obtained) *obtained = gCap.spec;
  SDL_Log("alsa_audio: capture opened %s (%u Hz, %u ch -> %d Hz stereo)", dev, rate, channels, gCap.spec.freq);
  gCap.running.store(true, std::memory_order_relaxed);
  gCap.paused.store(true, std::memory_order_relaxed);
  if (pthread_create(&gCap.thread, nullptr, captureThread, nullptr) != 0) {
    snd_pcm_close(gCap.pcm);
    gCap.pcm = nullptr;
    return 0;
  }
  gCap.started = true;
  return 1;
}

void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on) {
  if (dev == 1) gCap.paused.store(pause_on != 0, std::memory_order_relaxed);
}

void SDL_CloseAudioDevice(SDL_AudioDeviceID dev) {
  if (dev != 1) return;
  gCap.running.store(false, std::memory_order_relaxed);
  if (gCap.started) {
    pthread_join(gCap.thread, nullptr);
    gCap.started = false;
  }
  if (gCap.pcm) {
    snd_pcm_drop(gCap.pcm);
    snd_pcm_close(gCap.pcm);
    gCap.pcm = nullptr;
  }
}
