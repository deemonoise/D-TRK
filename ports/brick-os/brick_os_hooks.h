#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace brickos {

struct WifiScanEntry {
  std::string ssid;
  int rssi = -100;
  bool secured = false;
  bool connected = false;
};

struct OtaCheckResult {
  std::string tag;
  std::string sqshUrl;
  std::string sumsUrl;
  uint64_t sqshSize = 0;
  bool isNewer = false;
};

struct UiHooks {
  std::function<void(char* out, int n)> formatVolume;
  std::function<void(int delta)> editVolume;

  std::function<void(char* out, int n)> formatBrightness;
  std::function<void(int delta)> editBrightness;

  std::function<void(char* out, int n)> formatUsbAudio;
  std::function<void(int delta)> editUsbAudio;
  std::function<void()> requestUsbDrive;

  std::function<void(char* out, int n)> formatFnSwitch;
  std::function<void(int delta)> editFnSwitch;

  std::function<void(char* out, int n)> formatLeds;
  std::function<void(int delta)> editLeds;

  std::function<void(char* out, int n)> formatLedColor;
  std::function<void(int delta)> editLedColor;

  std::function<void(char* out, int n)> formatBottomView;
  std::function<void(int delta)> editBottomView;

  std::function<void(char* out, int n)> formatWifi;
  std::function<void(int delta)> editWifi;
  std::function<bool()> wifiEnabled;
  std::function<bool()> hasWifiConfig;
  std::function<std::string()> wifiCurrentSsid;
  std::function<std::string()> wifiIp;
  std::function<bool(std::vector<WifiScanEntry>& out, std::string* err)> scanWifi;
  std::function<bool(const std::string& ssid, const std::string& pass, std::string* err)> connectWifi;
  std::function<void()> forgetWifi;

  std::function<void(char* out, int n)> formatOsUpdate;
  std::function<bool(OtaCheckResult& out, std::string* err)> checkOta;
  std::function<bool(const OtaCheckResult& rel,
                     const std::function<void(uint32_t done, uint32_t total)>& onProgress,
                     std::string* err)>
      installOta;
  std::function<void()> requestReboot;

  std::function<void()> requestSleep;
  std::function<void()> requestPowerOff;
  std::function<uint32_t()> statusSeq;
};

inline UiHooks& uiHooks() {
  static UiHooks hooks;
  return hooks;
}

}  // namespace brickos
