#include "brick_battery.h"
#include "rg351v/port_profile.h"

#ifdef __SWITCH__
#include <switch.h>
#endif

#include <charconv>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace brick {
namespace {
std::string readLine(const std::string& path) {
  std::ifstream file(path);
  std::string line;
  std::getline(file, line);
  return line;
}

int readPercent(const std::string& path) {
  const auto text = readLine(path);
  int value;
  const auto end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, value);
  if (text.empty() || result.ec != std::errc{} || result.ptr != end || value < 0 || value > 100) return -1;
  return value;
}

ChargeStatus parseStatus(const std::string& status) {
  if (status == "Full") return ChargeStatus::Full;
  if (status == "Charging") return ChargeStatus::Charging;
  if (status == "Discharging") return ChargeStatus::Discharging;
  if (status == "Not charging") return ChargeStatus::NotCharging;
  return ChargeStatus::Unknown;
}

BatteryState readGenericLinux(const std::string& root) {
  BatteryState out;
  std::error_code ec;
  if (!std::filesystem::is_directory(root, ec)) return out;
  bool anyPower = false;
  bool powerOnline = false;
  bool batteryFound = false;
  for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
    if (ec || !entry.is_directory()) continue;
    const std::string dir = entry.path().string();
    const std::string type = readLine(dir + "/type");
    if (type == "Battery") {
      if (readLine(dir + "/present") == "0") continue;
      if (!batteryFound) {
        out.capacity = readPercent(dir + "/capacity");
        out.status = parseStatus(readLine(dir + "/status"));
        batteryFound = true;
      }
    } else if (type == "Mains" || type == "USB") {
      const std::string online = readLine(dir + "/online");
      if (online == "1") {
        anyPower = true;
        powerOnline = true;
      } else if (online == "0") {
        anyPower = true;
      }
    }
  }
  if (anyPower) out.usb = powerOnline ? UsbPower::Online : UsbPower::Offline;
  return out;
}
}  // namespace

BatteryState readBattery(const std::string& root) {
  BatteryState out;
#ifdef __SWITCH__
  (void)root;
  u32 pct = 0;
  if (R_SUCCEEDED(psmGetBatteryChargePercentage(&pct))) {
    out.capacity = static_cast<int>(pct <= 100 ? pct : 100);
  }
  PsmChargerType charger = PsmChargerType_Unconnected;
  if (R_SUCCEEDED(psmGetChargerType(&charger))) {
    const bool plugged = charger != PsmChargerType_Unconnected;
    out.usb = plugged ? UsbPower::Online : UsbPower::Offline;
    if (plugged) {
      out.status = (out.capacity >= 100) ? ChargeStatus::Full : ChargeStatus::Charging;
    } else {
      out.status = ChargeStatus::Discharging;
    }
  }
  return out;
#else
  const bool arkos = rg351v::selected();
  std::error_code ec;
  const std::string knownBat = root + (arkos ? "/battery" : "/axp2202-battery");
  const std::string knownUsb = root + (arkos ? "/usb" : "/axp2202-usb");
  if (!std::filesystem::is_directory(knownBat, ec) && !std::filesystem::is_directory(knownUsb, ec)) {
    return readGenericLinux(root);
  }
  const auto usb = readLine(root + (arkos ? "/usb/online" : "/axp2202-usb/online"));
  // ArkOS exposes USB and mains as separate power supplies.
  const auto ac = arkos ? readLine(root + "/ac/online") : "0";
  if (usb == "1" || ac == "1") out.usb = UsbPower::Online;
  if (usb == "0" && ac == "0") out.usb = UsbPower::Offline;

  const auto battery = root + (arkos ? "/battery/" : "/axp2202-battery/");
  if (readLine(battery + "present") == "0") return out;
  out.capacity = readPercent(battery + "capacity");
  out.status = parseStatus(readLine(battery + "status"));
  return out;
#endif
}

bool BatteryCache::update(const BatteryState& sample, uint32_t now) {
  const BatteryState before = state_;
  const auto accept = [now](auto& current, auto reading, auto unknown, uint32_t& lastValid) {
    if (reading != unknown) {
      current = reading;
      lastValid = now;
    } else if (now - lastValid >= 3000) {
      current = unknown;
    }
  };
  accept(state_.capacity, sample.capacity, -1, capacityAt_);
  accept(state_.status, sample.status, ChargeStatus::Unknown, statusAt_);
  accept(state_.usb, sample.usb, UsbPower::Unknown, usbAt_);
  return !(before == state_);
}

void BatteryState::percentText(char* text, size_t size) const {
  if (capacity < 0) std::snprintf(text, size, "--%%");
  else std::snprintf(text, size, "%d%%", capacity);
}

void BatteryState::describe(char* text, size_t size) const {
  const char* charge = "STATUS ?";
  switch (status) {
    case ChargeStatus::Charging: charge = "CHARGING"; break;
    case ChargeStatus::Full: charge = "FULL"; break;
    case ChargeStatus::Discharging: charge = "DISCHARGING"; break;
    case ChargeStatus::NotCharging: charge = "NOT CHARGING"; break;
    case ChargeStatus::Unknown: break;
  }
  char percent[8];
  percentText(percent, sizeof(percent));
  const char* power = usb == UsbPower::Online ? "ON" : usb == UsbPower::Offline ? "OFF" : "?";
  std::snprintf(text, size, "%s  USB %s  %s", percent, power, charge);
}
}  // namespace brick
