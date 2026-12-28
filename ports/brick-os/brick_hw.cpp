#include "brick_hw.h"
#include <SDL.h>

#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <linux/random.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace brickos {
namespace {

bool writeSysfs(const char* path, const char* val) {
  int fd = open(path, O_WRONLY);
  if (fd < 0) return false;
  const ssize_t n = write(fd, val, std::strlen(val));
  close(fd);
  return n > 0;
}

void readTrigger(const char* path) {
  // Allwinner usbc0 switches USB role via a read-trigger on usb_host / usb_device.
  int fd = open(path, O_RDONLY);
  if (fd < 0) return;
  char buf[32];
  (void)read(fd, buf, sizeof(buf));
  close(fd);
}

bool fileExists(const char* path) {
  struct stat st{};
  return stat(path, &st) == 0;
}

std::string firstUdcName() {
  DIR* dir = opendir("/sys/class/udc");
  if (!dir) return "";
  std::string found;
  while (auto* ent = readdir(dir)) {
    if (ent->d_name[0] == '.') continue;
    found = ent->d_name;
    break;
  }
  closedir(dir);
  return found;
}

std::string ensureUdcReady() {
  std::string udc = firstUdcName();
  if (!udc.empty()) return udc;
  // Trigger usbc0 switch to USB Device mode. Note: sunxi usb_manager's usb_device_scan_thread
  // sleeps 1000 ms before registering 5100000.udc-controller, so poll up to 3.5 seconds.
  writeSysfs("/sys/devices/platform/soc/usbc0/axp_5v", "0");
  readTrigger("/sys/devices/platform/soc/usbc0/usb_device");
  for (int i = 0; i < 35; ++i) {
    usleep(100000);
    udc = firstUdcName();
    if (!udc.empty()) return udc;
  }
  return "";
}

std::string readLastLine(const char* path) {
  std::ifstream f(path);
  std::string line, last;
  while (std::getline(f, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) line.pop_back();
    if (!line.empty()) last = line;
  }
  if (last.size() > 46) last.resize(46);
  return last;
}

uint32_t scaleColor(uint32_t rgb, int pct) {
  const uint32_t r = (((rgb >> 16) & 0xFFu) * pct) / 100u;
  const uint32_t g = (((rgb >> 8) & 0xFFu) * pct) / 100u;
  const uint32_t b = ((rgb & 0xFFu) * pct) / 100u;
  return (r << 16) | (g << 8) | b;
}

uint32_t resolveLedColor(LedColor c, uint32_t themeRgb) {
  switch (c) {
    case LedColor::Cyan: return 0x00C8FFu;
    case LedColor::Theme: return (themeRgb & 0xFFFFFFu) ? (themeRgb & 0xFFFFFFu) : 0x00C8FFu;
    case LedColor::Blue: return 0x1870FFu;
    case LedColor::Purple: return 0xA040FFu;
    case LedColor::Magenta: return 0xFF28A0u;
    case LedColor::Red: return 0xFF2020u;
    case LedColor::Orange: return 0xFF7800u;
    case LedColor::Amber: return 0xFFB800u;
    case LedColor::Green: return 0x18E050u;
    case LedColor::White: return 0xDDE8FFu;
    default: return 0x00C8FFu;
  }
}

uint32_t downbeatAccent(LedColor c, uint32_t baseRgb) {
  if (c == LedColor::Red || c == LedColor::Orange || c == LedColor::Amber) return 0xFFFFFFu;
  const uint32_t r = (baseRgb >> 16) & 0xFFu;
  const uint32_t g = (baseRgb >> 8) & 0xFFu;
  const uint32_t b = baseRgb & 0xFFu;
  if (r > 180 && b < 90 && g < 190) return 0xFFFFFFu;  // Warm theme accent -> crisp white downbeat
  return 0xFF8C00u;                                    // Cool color -> warm orange downbeat
}

void seedKernelEntropy() {
  // Linux 4.9.191 blocks getrandom() / std::random_device for ~80s waiting for CRNG init
  // on minimal headless boot. Credit real hardware-jitter + persistent seed entropy via RNDADDENTROPY.
  struct {
    int entropy_count;
    int buf_size;
    uint32_t buf[32];
  } pool{};
  pool.buf_size = sizeof(pool.buf);
  pool.entropy_count = pool.buf_size * 8;

  struct timespec ts1{}, ts2{};
  clock_gettime(CLOCK_MONOTONIC, &ts1);
  clock_gettime(CLOCK_REALTIME, &ts2);
  uint64_t mix = static_cast<uint64_t>(ts1.tv_nsec) ^ (static_cast<uint64_t>(ts2.tv_sec) << 17) ^
                 (static_cast<uint64_t>(ts2.tv_nsec) << 3) ^ (static_cast<uint64_t>(getpid()) << 32);

  if (int sfd = open("/userdata/settings/random-seed", O_RDONLY); sfd >= 0) {
    (void)read(sfd, pool.buf, sizeof(pool.buf));
    close(sfd);
  }
  for (int i = 0; i < 32; ++i) {
    clock_gettime(CLOCK_MONOTONIC, &ts1);
    mix ^= static_cast<uint64_t>(ts1.tv_nsec) + 0x9e3779b97f4a7c15ULL + (mix << 6) + (mix >> 2);
    pool.buf[i] ^= static_cast<uint32_t>(mix ^ (mix >> 32));
  }

  if (int rfd = open("/dev/urandom", O_WRONLY); rfd >= 0) {
    (void)ioctl(rfd, RNDADDENTROPY, &pool);
    close(rfd);
  }
  if (int sfd = open("/userdata/settings/random-seed", O_WRONLY | O_CREAT | O_TRUNC, 0600); sfd >= 0) {
    (void)write(sfd, pool.buf, sizeof(pool.buf));
    close(sfd);
  }
}

}  // namespace

void BrickHw::begin() {
  seedKernelEntropy();
  // Check if UAC2/UAC1 gadget support exists (built-in or loadable kernel module).
  hasUacGadget_ = fileExists("/lib/modules/4.9.191/usb_f_uac2.ko") ||
                  fileExists("/lib/modules/4.9.191/usb_f_uac1.ko") ||
                  fileExists("/sys/module/usb_f_uac2") ||
                  fileExists("/sys/module/usb_f_uac1");

  // Disable built-in kernel LED animations so D-TRK OS drives frame_hex directly.
  writeSysfs("/sys/class/led_anim/effect_enable", "0");
  writeSysfs("/sys/class/led_anim/anim_frames_enable", "0");
  writeSysfs("/sys/class/led_anim/max_scale", "60");

  // Keep bottom usbc0 in its native Device/OTG state (top USB-C is always Host for MIDI controllers).
  // Do NOT force usb_host on usbc0 here, as that unbinds 5100000.udc-controller!
  usbMode_ = UsbMode::Host;
  setBrightness(brightness_);
}

void BrickHw::shutdown() {
  ledsOff();
  if (usbMode_ != UsbMode::Host) setUsbMode(UsbMode::Host);
}

void BrickHw::applyBrightnessRaw(int raw) {
  raw = std::clamp(raw, 4, 255);
  char cmd[64];
  std::snprintf(cmd, sizeof(cmd), "/usr/bin/brightness set %d >/dev/null 2>&1", raw);
  (void)std::system(cmd);
}

void BrickHw::setBrightness(int pct) {
  brightness_ = std::clamp(pct, 5, 100);
  if (!dimmed_) {
    const int raw = 8 + (brightness_ * 247) / 100;
    applyBrightnessRaw(raw);
  }
}

void BrickHw::setDimmed(bool dim) {
  if (dimmed_ == dim) return;
  dimmed_ = dim;
  if (dimmed_) applyBrightnessRaw(8);
  else setBrightness(brightness_);
}

void BrickHw::setDisplayBlank(bool blank) {
  writeSysfs("/sys/class/graphics/fb0/blank", blank ? "4" : "0");
  if (!blank) setBrightness(brightness_);
}

void BrickHw::setLedMode(LedMode m) {
  ledMode_ = m;
  lastLedHash_ = 0xFFFFFFFFu;
  if (m == LedMode::Off) ledsOff();
}

void BrickHw::setLedColor(LedColor c) {
  ledColor_ = c;
  lastLedHash_ = 0xFFFFFFFFu;
}

void BrickHw::writeLedFrame(const uint32_t colors[23]) {
  // Format: 23 space-terminated 6-hex-digit RGB values ("RRGGBB RRGGBB ... ")
  char buf[23 * 7 + 4];
  int pos = 0;
  for (int i = 0; i < 23; ++i) {
    pos += std::snprintf(buf + pos, sizeof(buf) - pos, "%06X ", colors[i] & 0xFFFFFFu);
  }
  writeSysfs("/sys/class/led_anim/frame_hex", buf);
}

void BrickHw::ledsOff() {
  uint32_t off[23]{};
  writeLedFrame(off);
  lastLedHash_ = 0;
}

void BrickHw::updateLeds(const LedState& st) {
  if (ledMode_ == LedMode::Off && !st.usbDrive) return;
  const uint32_t now = SDL_GetTicks();
  if (now - lastLedMs_ < 33) return;  // 30 Hz LED update cap
  lastLedMs_ = now;

  const uint32_t baseRgb = resolveLedColor(ledColor_, st.themeAccentRgb);
  uint32_t c[23]{};
  if (st.usbDrive) {
    // Pulsing cyan/blue while acting as USB Drive.
    const int pulse = 35 + static_cast<int>((now / 25) % 60);
    const uint32_t col = scaleColor(0x00A8FFu, pulse > 65 ? 130 - pulse : pulse);
    for (int i = 0; i < 23; ++i) c[i] = col;
  } else if (ledMode_ == LedMode::Static) {
    const uint32_t base = st.muted ? 0x220404u : (st.recording ? 0x800808u : scaleColor(baseRgb, 32));
    for (int i = 0; i < 23; ++i) c[i] = base;
  } else {
    // Beat Sync mode: musical feedback across TrimUI Brick's 23 LEDs.
    uint32_t mainCol = scaleColor(baseRgb, 12);
    if (st.muted) {
      mainCol = 0x280404u;
    } else if (st.perfActive) {
      mainCol = 0xFFB000u;
    } else if (st.recording) {
      const bool beat = (st.stepInBar % 4) == 0;
      mainCol = beat ? 0xFF1818u : 0x480606u;
    } else if (st.playing) {
      if (st.stepInBar == 0) mainCol = downbeatAccent(ledColor_, baseRgb);  // Downbeat accent
      else if ((st.stepInBar % 4) == 0) mainCol = baseRgb;                  // Quarter-note pulse
      else mainCol = scaleColor(baseRgb, 18);
    }
    for (int i = 0; i < 23; ++i) c[i] = mainCol;
    if (st.fnOn) {
      // Subtle gold accent on first/last LEDs when physical Fn switch is ON.
      c[0] = 0xFFD000u;
      c[22] = 0xFFD000u;
    }
  }

  uint32_t h = 2166136261u;
  for (int i = 0; i < 23; ++i) h = (h ^ c[i]) * 16777619u;
  if (h != lastLedHash_) {
    lastLedHash_ = h;
    writeLedFrame(c);
  }
}

void BrickHw::teardownGadget() {
  if (!fileExists("/sys/kernel/config/usb_gadget/dtrk")) return;
  // IMPORTANT: On Allwinner's Linux 4.9 Android kernel (CONFIG_USB_CONFIGFS_UEVENT=y),
  // mkdir /sys/kernel/config/usb_gadget/<name> registers a singleton 'android0' sysfs device
  // that is NOT released on rmdir. So we NEVER rmdir the top-level gadget directory — we only
  // unbind UDC, unlink config functions, and remove function dirs so USB modes can switch endlessly!
  (void)std::system(
      "G=/sys/kernel/config/usb_gadget/dtrk; "
      "if [ -d \"$G\" ]; then "
      "  echo '' > \"$G/UDC\" 2>/dev/null || true; "
      "  rm -f \"$G/configs/c.1/mass_storage.usb0\" "
      "        \"$G/configs/c.1/uac2.usb0\" "
      "        \"$G/configs/c.1/uac1.usb0\" "
      "        \"$G/configs/c.1/midi.usb0\" 2>/dev/null || true; "
      "  rmdir \"$G/functions/mass_storage.usb0\" "
      "        \"$G/functions/uac2.usb0\" "
      "        \"$G/functions/uac1.usb0\" "
      "        \"$G/functions/midi.usb0\" 2>/dev/null || true; "
      "fi");
}

bool BrickHw::setupMassStorage(std::string* errOut) {
  // Flush & cleanly unmount /userdata (/dev/mmcblk0p5) before exposing it as a USB Mass Storage LUN.
  sync();
  const int umRc = std::system(
      "if grep -q ' /userdata ' /proc/mounts; then "
      "  umount /userdata 2>/tmp/usb-gadget.log || (sleep 0.2; umount /userdata 2>>/tmp/usb-gadget.log); "
      "fi");
  if (umRc != 0) {
    (void)std::system("ls -l /proc/[0-9]*/fd /proc/[0-9]*/cwd 2>/dev/null | grep userdata >>/tmp/usb-gadget.log 2>&1 || true");
    const std::string detail = readLastLine("/tmp/usb-gadget.log");
    if (errOut) *errOut = detail.empty() ? "Cannot unmount /userdata (busy)" : detail;
    return false;
  }

  const std::string udc = ensureUdcReady();
  if (udc.empty()) {
    (void)std::system("mount -t vfat -o rw,shortname=mixed,umask=000 /dev/mmcblk0p5 /userdata 2>/dev/null || true");
    if (errOut) *errOut = "No UDC controller (/sys/class/udc empty)";
    return false;
  }

  teardownGadget();
  char cmd[1400];
  std::snprintf(
      cmd, sizeof(cmd),
      "sh -c 'set -e; "
      "grep -q \" /sys/kernel/config \" /proc/mounts || mount -t configfs none /sys/kernel/config; "
      "G=/sys/kernel/config/usb_gadget/dtrk; "
      "mkdir -p $G $G/strings/0x409 $G/configs/c.1/strings/0x409 $G/functions/mass_storage.usb0; "
      "echo 0x0200 > $G/bcdUSB; "
      "echo 0x00 > $G/bDeviceClass; echo 0x00 > $G/bDeviceSubClass; echo 0x00 > $G/bDeviceProtocol; "
      "echo 0x1d6b > $G/idVendor; echo 0x0104 > $G/idProduct; "
      "echo deemonoise > $G/strings/0x409/manufacturer; "
      "echo \"D-TRK Storage\" > $G/strings/0x409/product; "
      "echo DTRK0001 > $G/strings/0x409/serialnumber; "
      "echo \"Mass Storage\" > $G/configs/c.1/strings/0x409/configuration; "
      "echo 0 > $G/functions/mass_storage.usb0/stall; "
      "echo 1 > $G/functions/mass_storage.usb0/lun.0/removable; "
      "echo 0 > $G/functions/mass_storage.usb0/lun.0/ro; "
      "echo /dev/mmcblk0p5 > $G/functions/mass_storage.usb0/lun.0/file; "
      "ln -s $G/functions/mass_storage.usb0 $G/configs/c.1/mass_storage.usb0; "
      "echo %s > $G/UDC' >/tmp/usb-gadget.log 2>&1",
      udc.c_str());
  const int rc = std::system(cmd);
  if (rc != 0) {
    teardownGadget();
    (void)std::system("mount -t vfat -o rw,shortname=mixed,umask=000 /dev/mmcblk0p5 /userdata 2>/dev/null || true");
    const std::string detail = readLastLine("/tmp/usb-gadget.log");
    if (errOut) *errOut = detail.empty() ? "USB Drive gadget init failed" : detail;
    return false;
  }
  return true;
}

bool BrickHw::setupAudioMidiGadget(std::string* errOut) {
  if (!hasUacGadget_) {
    if (errOut) *errOut = "UAC2 kernel module not installed";
    return false;
  }
  const std::string udc = ensureUdcReady();
  if (udc.empty()) {
    if (errOut) *errOut = "No UDC controller (/sys/class/udc empty)";
    return false;
  }
  teardownGadget();
  char cmd[1800];
  std::snprintf(
      cmd, sizeof(cmd),
      "sh -c 'set -e; "
      "grep -q \"^usb_f_uac2 \" /proc/modules || insmod /lib/modules/4.9.191/usb_f_uac2.ko; "
      "grep -q \"^usb_f_midi \" /proc/modules || insmod /lib/modules/4.9.191/usb_f_midi.ko || true; "
      "grep -q \" /sys/kernel/config \" /proc/mounts || mount -t configfs none /sys/kernel/config; "
      "G=/sys/kernel/config/usb_gadget/dtrk; "
      "mkdir -p $G $G/strings/0x409 $G/configs/c.1/strings/0x409 $G/functions/uac2.usb0; "
      "echo 0x0200 > $G/bcdUSB; "
      "echo 0xEF > $G/bDeviceClass; echo 0x02 > $G/bDeviceSubClass; echo 0x01 > $G/bDeviceProtocol; "
      "echo 0x1d6b > $G/idVendor; echo 0x0105 > $G/idProduct; "
      "echo deemonoise > $G/strings/0x409/manufacturer; "
      "echo \"D-TRK Audio+MIDI\" > $G/strings/0x409/product; "
      "echo DTRK0002 > $G/strings/0x409/serialnumber; "
      "echo \"Audio+MIDI\" > $G/configs/c.1/strings/0x409/configuration; "
      "echo 3 > $G/functions/uac2.usb0/p_chmask; "
      "echo 44100 > $G/functions/uac2.usb0/p_srate; "
      "echo 2 > $G/functions/uac2.usb0/p_ssize; "
      "echo 0 > $G/functions/uac2.usb0/c_chmask; "
      "ln -s $G/functions/uac2.usb0 $G/configs/c.1/uac2.usb0; "
      "if mkdir -p $G/functions/midi.usb0 2>/dev/null; then "
      "  echo 1 > $G/functions/midi.usb0/in_ports 2>/dev/null || true; "
      "  echo 1 > $G/functions/midi.usb0/out_ports 2>/dev/null || true; "
      "  ln -s $G/functions/midi.usb0 $G/configs/c.1/midi.usb0; "
      "fi; "
      "echo %s > $G/UDC' >/tmp/usb-gadget.log 2>&1",
      udc.c_str());
  const int rc = std::system(cmd);
  if (rc != 0) {
    teardownGadget();
    const std::string detail = readLastLine("/tmp/usb-gadget.log");
    if (errOut) *errOut = detail.empty() ? "USB Audio gadget setup failed" : detail;
    return false;
  }
  return true;
}

bool BrickHw::setUsbMode(UsbMode mode, std::string* errOut) {
  if (mode == usbMode_ && mode != UsbMode::Host) return true;

  // Always cleanly tear down previous gadget first.
  const bool wasDrive = (usbMode_ == UsbMode::Drive);
  teardownGadget();
  if (wasDrive) {
    usleep(150000);
    (void)std::system(
        "grep -q ' /userdata ' /proc/mounts || "
        "mount -t vfat -o rw,shortname=mixed,umask=000 /dev/mmcblk0p5 /userdata 2>/dev/null || "
        "mount /dev/mmcblk0p5 /userdata");
  }

  if (mode == UsbMode::Host) {
    // Keep bottom usbc0 unbound (ready for charging + instant gadget switch); top USB-C is always Host.
    usbMode_ = UsbMode::Host;
    return true;
  }
  if (mode == UsbMode::Drive) {
    if (!setupMassStorage(errOut)) {
      usbMode_ = UsbMode::Host;
      return false;
    }
    usbMode_ = UsbMode::Drive;
    return true;
  }
  if (mode == UsbMode::AudioMidi) {
    if (!setupAudioMidiGadget(errOut)) {
      usbMode_ = UsbMode::Host;
      return false;
    }
    usbMode_ = UsbMode::AudioMidi;
    return true;
  }
  return false;
}

bool BrickHw::hasWifiConfig() const {
  return fileExists("/userdata/settings/wifi.conf");
}

namespace {

std::string runCmdCapture(const char* cmd) {
  std::string out;
  FILE* fp = popen(cmd, "r");
  if (!fp) return out;
  char buf[256];
  while (size_t n = std::fread(buf, 1, sizeof(buf), fp)) out.append(buf, n);
  pclose(fp);
  return out;
}

std::string decodeWpaSsid(const std::string& raw) {
  std::string out;
  out.reserve(raw.size());
  for (size_t i = 0; i < raw.size(); ++i) {
    if (raw[i] == '\\' && i + 3 < raw.size() && raw[i + 1] == 'x') {
      auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
      };
      int hi = hex(raw[i + 2]), lo = hex(raw[i + 3]);
      if (hi >= 0 && lo >= 0) {
        char ch = static_cast<char>((hi << 4) | lo);
        if (ch != '\0') out.push_back(ch);
        i += 3;
        continue;
      }
    }
    out.push_back(raw[i]);
  }
  return out;
}

std::string escapeWpaQuoted(const std::string& in) {
  std::string out;
  out.reserve(in.size() + 4);
  for (char c : in) {
    if (c == '\\' || c == '"') out.push_back('\\');
    if (c >= 0x20 && c != 0x7f) out.push_back(c);
  }
  return out;
}

bool ensureWlanRadioUp(std::string* errOut) {
  if (!fileExists("/sys/class/net/wlan0")) {
    (void)std::system(
        "insmod /lib/modules/4.9.191/xradio_mac.ko 2>/dev/null || true; "
        "insmod /lib/modules/4.9.191/xradio_core.ko 2>/dev/null || true; "
        "insmod /lib/modules/4.9.191/xradio_wlan.ko 2>/dev/null || true");
    for (int i = 0; i < 20 && !fileExists("/sys/class/net/wlan0"); ++i) usleep(100000);
  }
  if (!fileExists("/sys/class/net/wlan0")) {
    if (errOut) *errOut = "WLAN0 NOT FOUND";
    return false;
  }
  if (std::system("ip link set wlan0 up 2>/dev/null") != 0) {
    if (errOut) *errOut = "WLAN0 UP FAILED";
    return false;
  }
  return true;
}

bool startWpaSupplicant(const char* confPath, bool startDhcp, std::string* errOut) {
  (void)std::system("killall wpa_supplicant udhcpc 2>/dev/null || true");
  usleep(150000);
  (void)std::system("mkdir -p /var/run/wpa_supplicant");
  char cmd[256];
  std::snprintf(cmd, sizeof(cmd), "wpa_supplicant -B -i wlan0 -c %s 2>/dev/null", confPath);
  if (std::system(cmd) != 0) {
    if (errOut) *errOut = "WPA START FAILED";
    return false;
  }
  // Wait briefly for control socket /var/run/wpa_supplicant/wlan0 to appear.
  for (int i = 0; i < 20 && !fileExists("/var/run/wpa_supplicant/wlan0"); ++i) usleep(50000);
  if (startDhcp) {
    (void)std::system("udhcpc -b -i wlan0 -q -s /usr/share/udhcpc/default.script >/dev/null 2>&1");
  }
  return true;
}

bool writeScanOnlyConf() {
  std::ofstream f("/tmp/wpa_scan.conf", std::ios::trunc);
  if (!f) return false;
  f << "ctrl_interface=/var/run/wpa_supplicant\n"
       "update_config=1\n";
  return f.good();
}

}  // namespace

bool BrickHw::setWifiEnabled(bool on, std::string* errOut) {
  if (!on) {
    (void)std::system("killall wpa_supplicant udhcpc 2>/dev/null || true");
    (void)std::system("ip link set wlan0 down 2>/dev/null || true");
    (void)std::system("rmmod xradio_wlan xradio_core xradio_mac 2>/dev/null || true");
    wifiOn_ = false;
    return true;
  }
  if (!ensureWlanRadioUp(errOut)) return false;
  const bool hasCfg = hasWifiConfig();
  const char* cfg = hasCfg ? "/userdata/settings/wifi.conf" : "/tmp/wpa_scan.conf";
  if (!hasCfg && !writeScanOnlyConf()) {
    if (errOut) *errOut = "WPA CONF FAILED";
    return false;
  }
  if (!startWpaSupplicant(cfg, hasCfg, errOut)) return false;
  wifiOn_ = true;
  return true;
}

bool BrickHw::scanWifi(std::vector<WifiNetwork>& out, std::string* errOut) {
  out.clear();
  if (!wifiOn_) {
    if (!setWifiEnabled(true, errOut)) return false;
  } else if (!fileExists("/var/run/wpa_supplicant/wlan0")) {
    const bool hasCfg = hasWifiConfig();
    if (!hasCfg) writeScanOnlyConf();
    if (!startWpaSupplicant(hasCfg ? "/userdata/settings/wifi.conf" : "/tmp/wpa_scan.conf", hasCfg, errOut))
      return false;
  }

  const std::string curSsid = wifiCurrentSsid();
  (void)runCmdCapture("wpa_cli -i wlan0 scan 2>/dev/null");
  std::string results;
  for (int attempt = 0; attempt < 16; ++attempt) {
    usleep(250000);
    results = runCmdCapture("wpa_cli -i wlan0 scan_results 2>/dev/null");
    // Wait until at least one non-header line appears (and give XR829 >= 1.5s to finish channels).
    const size_t nl = results.find('\n');
    if (attempt >= 6 && nl != std::string::npos && nl + 1 < results.size()) break;
  }

  std::size_t pos = 0;
  bool header = true;
  while (pos < results.size()) {
    size_t end = results.find('\n', pos);
    if (end == std::string::npos) end = results.size();
    std::string line = results.substr(pos, end - pos);
    pos = end + 1;
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    if (header) {
      header = false;
      continue;
    }
    if (line.empty()) continue;
    // Format: bssid \t freq \t signal \t flags \t ssid
    size_t t1 = line.find('\t');
    if (t1 == std::string::npos) continue;
    size_t t2 = line.find('\t', t1 + 1);
    if (t2 == std::string::npos) continue;
    size_t t3 = line.find('\t', t2 + 1);
    if (t3 == std::string::npos) continue;
    size_t t4 = line.find('\t', t3 + 1);
    if (t4 == std::string::npos) continue;

    const int rssi = std::atoi(line.substr(t2 + 1, t3 - t2 - 1).c_str());
    const std::string flags = line.substr(t3 + 1, t4 - t3 - 1);
    std::string ssid = decodeWpaSsid(line.substr(t4 + 1));
    if (ssid.empty()) continue;  // skip hidden SSIDs

    const bool secured = flags.find("WPA") != std::string::npos || flags.find("WEP") != std::string::npos ||
                         flags.find("RSN") != std::string::npos;
    const bool connected = !curSsid.empty() && ssid == curSsid;

    bool merged = false;
    for (auto& existing : out) {
      if (existing.ssid == ssid) {
        if (rssi > existing.rssi) existing.rssi = rssi;
        existing.secured = existing.secured || secured;
        existing.connected = existing.connected || connected;
        merged = true;
        break;
      }
    }
    if (!merged) out.push_back(WifiNetwork{ssid, rssi, secured, connected});
  }

  std::sort(out.begin(), out.end(), [](const WifiNetwork& a, const WifiNetwork& b) {
    if (a.connected != b.connected) return a.connected > b.connected;
    if (a.rssi != b.rssi) return a.rssi > b.rssi;
    return a.ssid < b.ssid;
  });
  return true;
}

bool BrickHw::connectWifi(const std::string& ssid, const std::string& password, std::string* errOut) {
  if (ssid.empty()) {
    if (errOut) *errOut = "EMPTY SSID";
    return false;
  }
  (void)std::system("mkdir -p /userdata/settings");
  {
    std::ofstream f("/userdata/settings/wifi.conf", std::ios::trunc);
    if (!f) {
      if (errOut) *errOut = "CANNOT WRITE WIFI.CONF";
      return false;
    }
    f << "ctrl_interface=/var/run/wpa_supplicant\n"
         "update_config=1\n"
         "network={\n"
         "    ssid=\"" << escapeWpaQuoted(ssid) << "\"\n";
    if (password.empty()) {
      f << "    key_mgmt=NONE\n";
    } else {
      f << "    psk=\"" << escapeWpaQuoted(password) << "\"\n";
    }
    f << "}\n";
    f.flush();
    if (!f.good()) {
      if (errOut) *errOut = "WIFI.CONF WRITE ERR";
      return false;
    }
  }
  sync();

  if (!ensureWlanRadioUp(errOut)) return false;
  if (!startWpaSupplicant("/userdata/settings/wifi.conf", true, errOut)) return false;
  wifiOn_ = true;

  // Poll up to ~12 seconds for association + DHCP IPv4 lease.
  bool sawHandshake = false;
  int disconnAfterHandshake = 0;
  for (int i = 0; i < 48; ++i) {
    usleep(250000);
    const std::string ip = wifiIp();
    if (!ip.empty()) return true;
    const std::string st = runCmdCapture("wpa_cli -i wlan0 status 2>/dev/null");
    if (st.find("4WAY_HANDSHAKE") != std::string::npos || st.find("GROUP_HANDSHAKE") != std::string::npos) {
      sawHandshake = true;
    } else if (sawHandshake && st.find("wpa_state=DISCONNECTED") != std::string::npos) {
      if (++disconnAfterHandshake >= 3) {
        if (errOut) *errOut = "WRONG PASSWORD";
        return false;
      }
    }
  }
  const std::string st = runCmdCapture("wpa_cli -i wlan0 status 2>/dev/null");
  if (st.find("wpa_state=COMPLETED") != std::string::npos) {
    if (errOut) *errOut = "NO DHCP IP";
  } else if (sawHandshake) {
    if (errOut) *errOut = "WRONG PASSWORD";
  } else {
    if (errOut) *errOut = "CONNECT TIMEOUT";
  }
  return false;
}

bool BrickHw::forgetWifi() {
  (void)setWifiEnabled(false, nullptr);
  (void)unlink("/userdata/settings/wifi.conf");
  sync();
  return true;
}

std::string BrickHw::wifiCurrentSsid() const {
  if (!wifiOn_) return "";
  const std::string st = runCmdCapture("wpa_cli -i wlan0 status 2>/dev/null");
  if (st.find("wpa_state=COMPLETED") == std::string::npos) return "";
  size_t pos = 0;
  while (pos < st.size()) {
    size_t end = st.find('\n', pos);
    if (end == std::string::npos) end = st.size();
    std::string line = st.substr(pos, end - pos);
    pos = end + 1;
    if (line.rfind("ssid=", 0) == 0) {
      std::string s = line.substr(5);
      while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) s.pop_back();
      return decodeWpaSsid(s);
    }
  }
  return "";
}

std::string BrickHw::wifiIp() const {
  if (!wifiOn_) return "";
  struct ifaddrs* ifa = nullptr;
  if (getifaddrs(&ifa) != 0) return "";
  std::string ip;
  for (auto* p = ifa; p; p = p->ifa_next) {
    if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET) continue;
    if (std::strcmp(p->ifa_name, "wlan0") != 0) continue;
    char buf[INET_ADDRSTRLEN]{};
    auto* sin = reinterpret_cast<struct sockaddr_in*>(p->ifa_addr);
    if (inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf))) {
      ip = buf;
      break;
    }
  }
  freeifaddrs(ifa);
  return ip;
}

std::string BrickHw::wifiSsid() const {
  std::ifstream f("/userdata/settings/wifi.conf");
  std::string line;
  while (std::getline(f, line)) {
    auto pos = line.find("ssid=");
    if (pos != std::string::npos) {
      std::string s = line.substr(pos + 5);
      s.erase(std::remove(s.begin(), s.end(), '"'), s.end());
      s.erase(std::remove(s.begin(), s.end(), '\r'), s.end());
      return s;
    }
  }
  return "";
}

void BrickHw::enterSleep() {
  ledsOff();
  setDisplayBlank(true);
  sync();
  writeSysfs("/sys/power/state", "mem");
  // Resumed from standby!
  setDisplayBlank(false);
  lastLedHash_ = 0xFFFFFFFFu;
}

void BrickHw::powerOff() {
  shutdown();
  setDisplayBlank(true);
  sync();
  (void)std::system("umount /userdata 2>/dev/null || true");
  sync();
  (void)std::system("/sbin/poweroff -f");
}

void BrickHw::reboot() {
  shutdown();
  setDisplayBlank(true);
  sync();
  (void)std::system("umount /userdata 2>/dev/null || true");
  sync();
  (void)std::system("/sbin/reboot -f");
}

}  // namespace brickos
