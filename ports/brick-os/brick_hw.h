#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace brickos {

struct WifiNetwork {
  std::string ssid;
  int rssi = -100;
  bool secured = false;
  bool connected = false;
};

enum class UsbMode : uint8_t {
  Host = 0,       // USB Host (MIDI controllers, USB audio interfaces)
  Drive = 1,      // USB Mass Storage (exposes DTRKDATA /dev/mmcblk0p5 safely)
  AudioMidi = 2,  // USB Audio + USB MIDI Gadget (requires uac2/uac1/midi kernel support)
};

enum class LedMode : uint8_t {
  Beat = 0,
  Static = 1,
  Off = 2,
};

enum class LedColor : uint8_t {
  Cyan = 0,
  Theme = 1,
  Blue = 2,
  Purple = 3,
  Magenta = 4,
  Red = 5,
  Orange = 6,
  Amber = 7,
  Green = 8,
  White = 9,
  Count = 10,
};

enum class FnAction : uint8_t {
  Mute = 0,       // Hardware audio mute when Fn is toggled on
  PerfLatch = 1,  // Toggle PERF visual / pad mode
  LedOff = 2,     // Quick-kill all RGB LEDs
  DimScreen = 3,  // Dim backlight to minimum
  ShiftLock = 4,  // Hold Shift/Select modifier while Fn is on
};

struct LedState {
  bool playing = false;
  bool recording = false;
  bool perfActive = false;
  bool usbDrive = false;
  bool fnOn = false;
  bool muted = false;
  uint8_t stepInBar = 0;         // 0..15
  uint32_t themeAccentRgb = 0x00C8FFu;
};

class BrickHw {
 public:
  void begin();
  void shutdown();

  // Brightness (5..100%)
  int brightness() const { return brightness_; }
  void setBrightness(int pct);
  void setDimmed(bool dim);
  void setDisplayBlank(bool blank);

  // RGB LEDs (23 LEDs via /sys/class/led_anim/frame_hex)
  LedMode ledMode() const { return ledMode_; }
  void setLedMode(LedMode m);
  LedColor ledColor() const { return ledColor_; }
  void setLedColor(LedColor c);
  void updateLeds(const LedState& st);
  void ledsOff();

  // USB Role & Gadgets
  UsbMode usbMode() const { return usbMode_; }
  bool hasUsbAudioGadget() const { return hasUacGadget_; }
  bool setUsbMode(UsbMode mode, std::string* errOut = nullptr);

  // Wi-Fi (xradio_wlan + wpa_supplicant + wpa_cli + udhcpc, saved in /userdata/settings/wifi.conf)
  bool wifiEnabled() const { return wifiOn_; }
  bool hasWifiConfig() const;
  bool setWifiEnabled(bool on, std::string* errOut = nullptr);
  bool scanWifi(std::vector<WifiNetwork>& out, std::string* errOut = nullptr);
  bool connectWifi(const std::string& ssid, const std::string& password, std::string* errOut = nullptr);
  bool forgetWifi();
  std::string wifiIp() const;
  std::string wifiSsid() const;
  std::string wifiCurrentSsid() const;

  // Power management
  void enterSleep();
  void powerOff();
  void reboot();

 private:
  void applyBrightnessRaw(int raw);
  void writeLedFrame(const uint32_t colors[23]);
  void teardownGadget();
  bool setupMassStorage(std::string* errOut);
  bool setupAudioMidiGadget(std::string* errOut);

  int brightness_ = 75;
  bool dimmed_ = false;
  LedMode ledMode_ = LedMode::Beat;
  LedColor ledColor_ = LedColor::Cyan;
  UsbMode usbMode_ = UsbMode::Host;
  bool hasUacGadget_ = false;
  bool wifiOn_ = false;
  uint32_t lastLedMs_ = 0;
  uint32_t lastLedHash_ = 0;
};

}  // namespace brickos
