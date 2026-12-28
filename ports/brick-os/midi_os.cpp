// Native USB MIDI (ALSA sequencer) + standalone BLE MIDI Central (Linux kernel AF_BLUETOOTH
// HCI + L2CAP ATT CID 4) for D-TRK OS on TrimUI Brick — zero BlueZ/D-Bus/PipeWire/Python needed!
#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sound/asequencer.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Arduino.h"
#include "ble_midi_parse.h"
#include "hw/ble_midi.h"

namespace hw::ble {
namespace {

// --- Minimal Linux kernel Bluetooth ABI definitions (zero libbluetooth-dev dependency) ---
constexpr int kAfBluetooth = 31;
constexpr int kBtProtoL2cap = 0;
constexpr int kBtProtoHci = 1;
constexpr int kSolBluetooth = 274;
constexpr int kSolHci = 0;
constexpr int kHciFilter = 2;
constexpr int kBtSecurity = 4;
constexpr uint8_t kBtSecurityLow = 1;
constexpr uint8_t kBtSecurityMedium = 2;
constexpr uint8_t kBdAddrLePublic = 1;
constexpr uint8_t kBdAddrLeRandom = 2;
constexpr uint16_t kAttCid = 4;
constexpr unsigned long kHciDevUp = _IOW('H', 201, int);

// Stored in Found::type so BLE devices are cleanly distinguished from ALSA USB ports (type == 0).
constexpr uint8_t kBleTypePublic = 0x10;
constexpr uint8_t kBleTypeRandom = 0x11;

struct __attribute__((packed)) BdAddr {
  uint8_t b[6];
};

struct SockAddrHci {
  sa_family_t hci_family;
  uint16_t hci_dev;
  uint16_t hci_channel;
};

struct SockAddrL2 {
  sa_family_t l2_family;
  uint16_t l2_psm;
  BdAddr l2_bdaddr;
  uint16_t l2_cid;
  uint8_t l2_bdaddr_type;
};

struct HciFilter {
  uint32_t type_mask;
  uint32_t event_mask[2];
  uint16_t opcode;
};

struct BtSecurity {
  uint8_t level;
  uint8_t key_size;
};

// Standard Apple / MIDI.org BLE-MIDI UUIDs (little-endian byte order for ATT / AD packets).
// Service:        03B80E5A-EDE8-4B33-A751-6CE34EC4C700
constexpr uint8_t kMidiServiceUuidLe[16] = {
    0x00, 0xC7, 0xC4, 0x4E, 0xE3, 0x6C, 0x51, 0xA7,
    0x33, 0x4B, 0xE8, 0xED, 0x5A, 0x0E, 0xB8, 0x03};
// Characteristic: 7772E5DB-3868-4112-A1A9-F2669D106BF3
constexpr uint8_t kMidiCharUuidLe[16] = {
    0xF3, 0x6B, 0x10, 0x9D, 0x66, 0xF2, 0xA9, 0xA1,
    0x12, 0x41, 0x68, 0x38, 0xDB, 0xE5, 0x72, 0x77};

// ATT opcodes
constexpr uint8_t kAttErrorRsp = 0x01;
constexpr uint8_t kAttMtuReq = 0x02;
constexpr uint8_t kAttMtuRsp = 0x03;
constexpr uint8_t kAttFindInfoReq = 0x04;
constexpr uint8_t kAttFindInfoRsp = 0x05;
constexpr uint8_t kAttReadByTypeReq = 0x08;
constexpr uint8_t kAttReadByTypeRsp = 0x09;
constexpr uint8_t kAttWriteReq = 0x12;
constexpr uint8_t kAttWriteRsp = 0x13;
constexpr uint8_t kAttHandleNotify = 0x1B;
constexpr uint8_t kAttWriteCmd = 0x52;

inline uint16_t readLe16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
inline void writeLe16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFF);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}

bool isBleType(uint8_t t) { return t == kBleTypePublic || t == kBleTypeRandom || t == 0xFF; }

bool parseMac(const std::string& s, BdAddr& out) {
  unsigned v[6]{};
  if (s.size() != 17) return false;
  if (std::sscanf(s.c_str(), "%02x:%02x:%02x:%02x:%02x:%02x", &v[5], &v[4], &v[3], &v[2], &v[1], &v[0]) != 6)
    return false;
  for (int i = 0; i < 6; ++i) out.b[i] = static_cast<uint8_t>(v[i]);
  return true;
}

std::string formatMac(const uint8_t le[6]) {
  char buf[18];
  std::snprintf(buf, sizeof(buf), "%02x:%02x:%02x:%02x:%02x:%02x",
                le[5], le[4], le[3], le[2], le[1], le[0]);
  return buf;
}

bool pathExists(const char* p) {
  struct stat st{};
  return stat(p, &st) == 0;
}

// --- Lazy XR829 Bluetooth HCI bring-up (takes ~3s on first use; zero boot cost when unused) ---
std::mutex gHciMutex;
bool gHciReady = false;

bool sendHciCmd(int fd, uint16_t ogf, uint16_t ocf, const uint8_t* params, uint8_t plen) {
  uint8_t pkt[1 + 3 + 255];
  const uint16_t opcode = static_cast<uint16_t>((ogf << 10) | ocf);
  pkt[0] = 0x01;  // HCI_COMMAND_PKT
  writeLe16(pkt + 1, opcode);
  pkt[3] = plen;
  if (plen && params) std::memcpy(pkt + 4, params, plen);
  if (write(fd, pkt, 4 + plen) != 4 + plen) return false;

  // Wait up to 600 ms for HCI_EVENT_PKT Command Complete / Command Status for this opcode.
  const uint32_t deadline = SDL_GetTicks() + 600;
  while (!SDL_TICKS_PASSED(SDL_GetTicks(), deadline)) {
    struct pollfd pfd{fd, POLLIN, 0};
    if (poll(&pfd, 1, 100) <= 0) continue;
    uint8_t ev[260];
    const ssize_t n = read(fd, ev, sizeof(ev));
    if (n < 6 || ev[0] != 0x04) continue;
    if (ev[1] == 0x0E && n >= 7 && readLe16(ev + 4) == opcode) {
      return ev[6] == 0x00 || ev[6] == 0x0C;  // OK or Command Disallowed (already in state)
    }
    if (ev[1] == 0x0F && n >= 7 && readLe16(ev + 5) == opcode) {
      return ev[3] == 0x00;
    }
  }
  return false;
}

bool ensureHciUp() {
  std::lock_guard<std::mutex> lk(gHciMutex);
  if (gHciReady && pathExists("/sys/class/bluetooth/hci0")) return true;

  if (!pathExists("/sys/class/bluetooth/hci0")) {
    SDL_Log("ble: initializing XR829 Bluetooth controller on /dev/ttyS1...");
    (void)std::system(
        "echo 0 > /sys/class/rfkill/rfkill0/state 2>/dev/null || true; "
        "sleep 0.15; "
        "echo 1 > /sys/class/rfkill/rfkill0/state 2>/dev/null || true; "
        "sleep 0.25; "
        "/usr/bin/rtk_hciattach -s 115200 /dev/ttyS1 xradio 1500000 </dev/null >/tmp/bt-init.log 2>&1 || true");
    for (int i = 0; i < 30 && !pathExists("/sys/class/bluetooth/hci0"); ++i) usleep(100000);
    if (!pathExists("/sys/class/bluetooth/hci0")) {
      SDL_Log("ble: hci0 did not appear (see /tmp/bt-init.log)");
      return false;
    }
  }

  int fd = socket(kAfBluetooth, SOCK_RAW | SOCK_CLOEXEC, kBtProtoHci);
  if (fd < 0) return false;
  if (ioctl(fd, kHciDevUp, 0) < 0 && errno != EALREADY) {
    SDL_Log("ble: HCIDEVUP failed: %s", std::strerror(errno));
    close(fd);
    return false;
  }
  SockAddrHci addr{};
  addr.hci_family = kAfBluetooth;
  addr.hci_dev = 0;
  if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
    HciFilter flt{};
    flt.type_mask = (1u << 0x04);  // HCI_EVENT_PKT
    flt.event_mask[0] = (1u << 0x0E) | (1u << 0x0F);
    setsockopt(fd, kSolHci, kHciFilter, &flt, sizeof(flt));
    // Ensure LE Host Supported is enabled on dual-mode XR829 controller.
    const uint8_t leHost[2] = {0x01, 0x00};
    (void)sendHciCmd(fd, 0x03, 0x006D, leHost, 2);
  }
  close(fd);
  gHciReady = true;
  SDL_Log("ble: hci0 is UP and ready");
  return true;
}

// --- Lock-free SPSC ring buffers for BLE MIDI IN & OUT ---
template <typename T, int Cap>
struct Ring {
  static_assert((Cap & (Cap - 1)) == 0, "power of 2");
  std::array<T, Cap> buf{};
  std::atomic<uint32_t> head{0};
  std::atomic<uint32_t> tail{0};

  bool push(const T& v) {
    const uint32_t h = head.load(std::memory_order_relaxed);
    const uint32_t t = tail.load(std::memory_order_acquire);
    if (h - t >= Cap) return false;
    buf[h & (Cap - 1)] = v;
    head.store(h + 1, std::memory_order_release);
    return true;
  }
  bool pop(T& out) {
    const uint32_t t = tail.load(std::memory_order_relaxed);
    const uint32_t h = head.load(std::memory_order_acquire);
    if (t == h) return false;
    out = buf[t & (Cap - 1)];
    tail.store(t + 1, std::memory_order_release);
    return true;
  }
  void clear() { tail.store(head.load(std::memory_order_acquire), std::memory_order_release); }
};

Ring<mt::MidiMsg, 128> gBleInRing;
Ring<mt::TimedMsg, 128> gBleOutRing;

// --- Shared MIDI state (ALSA USB + native BLE) ---
int gSeqFd = -1;
snd_seq_addr gSeqLocal{}, gSeqPeers[2]{};
std::string gSelected[2], gLabels[2];
uint8_t gSelType[2]{};
bool gSlotIsBle[2]{};
bool gUsbActive[2]{};
std::atomic<bool> gBleActive[2]{false, false};
std::atomic<bool> gClockOn{true}, gFresh{false}, gReady{false};
std::atomic<bool> gOutIsBle{false};
std::atomic<uint32_t> gDropsIn{0}, gDropsOut{0}, gConnects{0};
std::mutex gStateMutex;

// BLE worker thread synchronization
std::thread gBleThread;
std::atomic<bool> gBleThreadRun{false};
std::atomic<bool> gScanPause{false};
std::atomic<bool> gScanPausedAck{false};
std::atomic<uint32_t> gConfigSeq{0};
int gWakeFd = -1;

void wakeBleWorker() {
  if (gWakeFd >= 0) {
    const uint64_t one = 1;
    (void)write(gWakeFd, &one, sizeof(one));
  }
}

void syncOutReadyLocked() {
  const bool outBle = gSlotIsBle[1];
  gOutIsBle.store(outBle, std::memory_order_relaxed);
  const bool up = outBle ? gBleActive[1].load(std::memory_order_acquire) : gUsbActive[1];
  gReady.store(up, std::memory_order_release);
}

// --- ALSA Sequencer (USB MIDI Host + USB MIDI Gadget) ---
bool openSeqPort() {
  if (gSeqFd >= 0) return true;
  gSeqFd = open("/dev/snd/seq", O_RDWR | O_NONBLOCK | O_CLOEXEC);
  if (gSeqFd < 0) return false;
  int client = -1;
  snd_seq_port_info info{};
  info.capability = SNDRV_SEQ_PORT_CAP_READ | SNDRV_SEQ_PORT_CAP_WRITE | SNDRV_SEQ_PORT_CAP_SUBS_READ |
                    SNDRV_SEQ_PORT_CAP_SUBS_WRITE;
  info.type = SNDRV_SEQ_PORT_TYPE_MIDI_GENERIC | SNDRV_SEQ_PORT_TYPE_APPLICATION;
  std::strcpy(info.name, "D-TRK");
  if (ioctl(gSeqFd, SNDRV_SEQ_IOCTL_CLIENT_ID, &client) >= 0) info.addr.client = client;
  if (client < 0 || ioctl(gSeqFd, SNDRV_SEQ_IOCTL_CREATE_PORT, &info) < 0) {
    close(gSeqFd);
    gSeqFd = -1;
    return false;
  }
  gSeqLocal = {static_cast<uint8_t>(client), info.addr.port};
  snd_seq_client_info c{};
  c.client = client;
  if (ioctl(gSeqFd, SNDRV_SEQ_IOCTL_GET_CLIENT_INFO, &c) == 0) {
    std::strcpy(c.name, "D-TRK");
    ioctl(gSeqFd, SNDRV_SEQ_IOCTL_SET_CLIENT_INFO, &c);
  }
  return true;
}

template <class Visitor>
void forSeqPorts(Visitor visit) {
  snd_seq_client_info c{};
  c.client = -1;
  while (ioctl(gSeqFd, SNDRV_SEQ_IOCTL_QUERY_NEXT_CLIENT, &c) == 0) {
    if (!c.client || c.client == gSeqLocal.client) continue;
    snd_seq_port_info p{};
    p.addr.client = c.client;
    p.addr.port = 255;
    while (ioctl(gSeqFd, SNDRV_SEQ_IOCTL_QUERY_NEXT_PORT, &p) == 0) {
      if (!(p.capability & (SNDRV_SEQ_PORT_CAP_SUBS_READ | SNDRV_SEQ_PORT_CAP_SUBS_WRITE))) continue;
      uint64_t h = 14695981039346656037ull;
      for (auto* s = c.name; *s; ++s) h = (h ^ uint8_t(*s)) * 1099511628211ull;
      h = (h ^ p.addr.port) * 1099511628211ull;
      Found device{};
      std::snprintf(device.addr, sizeof(device.addr), "%02x:%02x:%02x:%02x:%02x:%02x", unsigned(h >> 40) & 255,
                    unsigned(h >> 32) & 255, unsigned(h >> 24) & 255, unsigned(h >> 16) & 255,
                    unsigned(h >> 8) & 255, unsigned(h) & 255);
      std::snprintf(device.name, sizeof(device.name), "%.*s", kNameMax - 1, p.name[0] ? p.name : c.name);
      device.type = 0;
      visit(device, p);
    }
  }
}

void seqSubscribe(int i, snd_seq_addr remote, bool connect) {
  snd_seq_port_subscribe sub{};
  sub.sender = i ? gSeqLocal : remote;
  sub.dest = i ? remote : gSeqLocal;
  const bool ok = ioctl(gSeqFd, connect ? SNDRV_SEQ_IOCTL_SUBSCRIBE_PORT : SNDRV_SEQ_IOCTL_UNSUBSCRIBE_PORT, &sub) == 0;
  gUsbActive[i] = connect && (ok || (errno == EBUSY && ioctl(gSeqFd, SNDRV_SEQ_IOCTL_GET_SUBSCRIPTION, &sub) == 0));
  if (i) {
    syncOutReadyLocked();
    if (gUsbActive[i]) gFresh.store(true, std::memory_order_release);
  } else if (gUsbActive[i]) {
    gConnects.fetch_add(1, std::memory_order_relaxed);
  }
  gSeqPeers[i] = remote;
}

void refreshUsbLocked() {
  if (!openSeqPort()) return;
  bool seen[2]{};
  forSeqPorts([&](const Found& dev, const snd_seq_port_info& p) {
    for (int i = 0; i < 2; ++i) {
      if (!gSlotIsBle[i] && !gSelected[i].empty() && gSelected[i] == dev.addr) {
        seen[i] = true;
        if (!gUsbActive[i] || gSeqPeers[i].client != p.addr.client) seqSubscribe(i, p.addr, true);
        if (gUsbActive[i]) gLabels[i] = dev.name;
      }
    }
  });
  for (int i = 0; i < 2; ++i) {
    if (!gSlotIsBle[i] && !seen[i]) {
      gUsbActive[i] = false;
    }
  }
  syncOutReadyLocked();
}

bool decodeSeq(const snd_seq_event& ev, mt::MidiMsg& m) {
  auto n = ev.data.note;
  auto c = ev.data.control;
  auto ch = c.channel & 15;
  switch (ev.type) {
    case SNDRV_SEQ_EVENT_NOTEOFF:
    case SNDRV_SEQ_EVENT_NOTEON:
    case SNDRV_SEQ_EVENT_KEYPRESS:
      m = {uint8_t(((ev.type == SNDRV_SEQ_EVENT_NOTEON    ? 0x90
                     : ev.type == SNDRV_SEQ_EVENT_NOTEOFF ? 0x80
                                                          : 0xA0)) |
                   n.channel),
           n.note, n.velocity};
      return true;
    case SNDRV_SEQ_EVENT_CONTROLLER:
      m = {uint8_t(0xb0 | ch), uint8_t(c.param), uint8_t(c.value)};
      return true;
    case SNDRV_SEQ_EVENT_PGMCHANGE:
    case SNDRV_SEQ_EVENT_CHANPRESS:
      m = {uint8_t((ev.type == SNDRV_SEQ_EVENT_PGMCHANGE ? 0xc0 : 0xd0) | ch), uint8_t(c.value), 0};
      return true;
    case SNDRV_SEQ_EVENT_PITCHBEND:
      m = {uint8_t(0xe0 | ch), uint8_t((c.value + 8192) & 127), uint8_t((c.value + 8192) >> 7)};
      return true;
    case SNDRV_SEQ_EVENT_START:
      m = {0xfa, 0, 0};
      return true;
    case SNDRV_SEQ_EVENT_CONTINUE:
      m = {0xfb, 0, 0};
      return true;
    case SNDRV_SEQ_EVENT_STOP:
      m = {0xfc, 0, 0};
      return true;
    default:
      return false;
  }
}

bool outputSeq(const uint8_t* b, uint8_t n) {
  if (!n || gSeqFd < 0) return false;
  snd_seq_event ev{};
  ev.source = gSeqLocal;
  ev.dest = gSeqPeers[1];
  ev.queue = SNDRV_SEQ_QUEUE_DIRECT;
  const int high = b[0] >> 4, ch = b[0] & 15;
  if (high == 15) {
    switch (b[0]) {
      case 0xf8:
        if (!gClockOn.load(std::memory_order_relaxed)) return false;
        ev.type = SNDRV_SEQ_EVENT_CLOCK;
        break;
      case 0xfa: ev.type = SNDRV_SEQ_EVENT_START; break;
      case 0xfb: ev.type = SNDRV_SEQ_EVENT_CONTINUE; break;
      case 0xfc: ev.type = SNDRV_SEQ_EVENT_STOP; break;
      default: return false;
    }
  } else {
    if (high < 8 || n < 1 + mt::midiDataLen(b[0])) return false;
    static constexpr unsigned char types[] = {SNDRV_SEQ_EVENT_NOTEOFF,   SNDRV_SEQ_EVENT_NOTEON,
                                              SNDRV_SEQ_EVENT_KEYPRESS,  SNDRV_SEQ_EVENT_CONTROLLER,
                                              SNDRV_SEQ_EVENT_PGMCHANGE, SNDRV_SEQ_EVENT_CHANPRESS,
                                              SNDRV_SEQ_EVENT_PITCHBEND};
    ev.type = types[high - 8];
    if (high <= 10) {
      ev.data.note.channel = ch;
      ev.data.note.note = b[1];
      ev.data.note.velocity = b[2];
    } else {
      ev.data.control.channel = ch;
      ev.data.control.param = high == 11 ? b[1] : 0;
      ev.data.control.value = high == 11 ? b[2] : high == 14 ? ((b[2] << 7) | b[1]) - 8192 : b[1];
    }
  }
  if (write(gSeqFd, &ev, sizeof(ev)) == sizeof(ev)) return true;
  gDropsOut.fetch_add(1, std::memory_order_relaxed);
  return false;
}

// --- Native BLE MIDI Central (L2CAP ATT CID 4) ---
struct BlePeerConn {
  int fd = -1;
  std::string addr;
  uint8_t addrType = kBleTypeRandom;
  bool wantIn = false;
  bool wantOut = false;
  uint16_t mtu = 23;
  uint16_t midiValHandle = 0;
  uint16_t midiCccdHandle = 0;
  mt::BleMidiParser parser;
  uint32_t nextRetryMs = 0;

  void closeConn() {
    if (fd >= 0) {
      close(fd);
      fd = -1;
    }
    mtu = 23;
    midiValHandle = 0;
    midiCccdHandle = 0;
    parser.reset();
  }
};

// Blocking ATT request/response helper during GATT setup (handles peer MTU requests inline).
bool attExchange(int fd, const uint8_t* req, int reqLen, uint8_t* rsp, int rspCap, int& rspLen,
                 uint16_t& curMtu, int timeoutMs = 2000) {
  if (send(fd, req, reqLen, MSG_NOSIGNAL) != reqLen) return false;
  const uint32_t deadline = SDL_GetTicks() + static_cast<uint32_t>(timeoutMs);
  while (!SDL_TICKS_PASSED(SDL_GetTicks(), deadline)) {
    if (!gBleThreadRun.load(std::memory_order_relaxed) || gScanPause.load(std::memory_order_relaxed)) return false;
    struct pollfd pfd{fd, POLLIN, 0};
    const int pr = poll(&pfd, 1, 100);
    if (pr <= 0) continue;
    if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) return false;
    const ssize_t n = recv(fd, rsp, rspCap, 0);
    if (n <= 0) return false;
    if (rsp[0] == kAttHandleNotify) continue;  // ignore early notifications during setup
    if (rsp[0] == kAttMtuReq && n >= 3) {
      const uint16_t peerMtu = readLe16(rsp + 1);
      curMtu = static_cast<uint16_t>(std::clamp<int>(peerMtu, 23, 247));
      uint8_t mRsp[3] = {kAttMtuRsp, 0, 0};
      writeLe16(mRsp + 1, curMtu);
      (void)send(fd, mRsp, 3, MSG_NOSIGNAL);
      continue;
    }
    rspLen = static_cast<int>(n);
    return true;
  }
  return false;
}

bool connectBlePeer(BlePeerConn& c, std::string& discoveredName) {
  c.closeConn();
  BdAddr peerMac{};
  if (!parseMac(c.addr, peerMac)) return false;

  auto tryAddrType = [&](uint8_t l2AddrType) -> int {
    int fd = socket(kAfBluetooth, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, kBtProtoL2cap);
    if (fd < 0) return -1;

    SockAddrL2 src{};
    src.l2_family = kAfBluetooth;
    src.l2_cid = kAttCid;
    src.l2_bdaddr_type = kBdAddrLePublic;
    if (bind(fd, reinterpret_cast<sockaddr*>(&src), sizeof(src)) < 0) {
      close(fd);
      return -1;
    }

    BtSecurity sec{kBtSecurityLow, 0};
    setsockopt(fd, kSolBluetooth, kBtSecurity, &sec, sizeof(sec));

    SockAddrL2 dst{};
    dst.l2_family = kAfBluetooth;
    dst.l2_cid = kAttCid;
    dst.l2_bdaddr = peerMac;
    dst.l2_bdaddr_type = l2AddrType;

    int rc = connect(fd, reinterpret_cast<sockaddr*>(&dst), sizeof(dst));
    if (rc < 0 && errno != EINPROGRESS) {
      close(fd);
      return -1;
    }
    const uint32_t deadline = SDL_GetTicks() + 4500;
    while (!SDL_TICKS_PASSED(SDL_GetTicks(), deadline)) {
      if (!gBleThreadRun.load(std::memory_order_relaxed) || gScanPause.load(std::memory_order_relaxed)) {
        close(fd);
        return -1;
      }
      struct pollfd pfd{fd, POLLOUT, 0};
      const int pr = poll(&pfd, 1, 100);
      if (pr < 0) {
        close(fd);
        return -1;
      }
      if (pr == 0) continue;
      int soErr = 0;
      socklen_t len = sizeof(soErr);
      if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &soErr, &len) == 0 && soErr == 0) {
        return fd;
      }
      close(fd);
      return -1;
    }
    close(fd);
    return -1;
  };

  const uint8_t primaryType = (c.addrType == kBleTypePublic) ? kBdAddrLePublic : kBdAddrLeRandom;
  const uint8_t fallbackType = (primaryType == kBdAddrLeRandom) ? kBdAddrLePublic : kBdAddrLeRandom;
  int fd = tryAddrType(primaryType);
  if (fd < 0 && c.addrType == 0xFF) fd = tryAddrType(fallbackType);
  if (fd < 0) return false;

  uint16_t mtu = 23;
  uint8_t rsp[260];
  int rspLen = 0;

  // 1. Exchange MTU (up to 247 bytes for efficient BLE-MIDI chords/bursts).
  {
    uint8_t req[3] = {kAttMtuReq, 0, 0};
    writeLe16(req + 1, 247);
    if (attExchange(fd, req, 3, rsp, sizeof(rsp), rspLen, mtu, 1500) && rsp[0] == kAttMtuRsp && rspLen >= 3) {
      mtu = static_cast<uint16_t>(std::clamp<int>(readLe16(rsp + 1), 23, 247));
    }
  }

  // 2. Discover BLE-MIDI characteristic (UUID 7772E5DB-3868-4112-A1A9-F2669D106BF3) via Read By Type 0x2803.
  uint16_t valHandle = 0;
  bool upgradedSec = false;
  uint16_t startH = 0x0001;
  while (startH < 0xFFFF && valHandle == 0) {
    uint8_t req[7];
    req[0] = kAttReadByTypeReq;
    writeLe16(req + 1, startH);
    writeLe16(req + 3, 0xFFFF);
    writeLe16(req + 5, 0x2803);  // Characteristic Declaration
    if (!attExchange(fd, req, 7, rsp, sizeof(rsp), rspLen, mtu, 2000)) {
      close(fd);
      return false;
    }
    if (rsp[0] == kAttErrorRsp && rspLen >= 5) {
      const uint8_t err = rsp[4];
      if (!upgradedSec && (err == 0x05 || err == 0x0F || err == 0x0C)) {
        // Peer requires link encryption (e.g. Apple/iOS BLE-MIDI): upgrade to Just Works encryption & retry.
        upgradedSec = true;
        BtSecurity sec{kBtSecurityMedium, 0};
        setsockopt(fd, kSolBluetooth, kBtSecurity, &sec, sizeof(sec));
        usleep(250000);
        continue;
      }
      break;
    }
    if (rsp[0] != kAttReadByTypeRsp || rspLen < 4) break;
    const int itemLen = rsp[1];
    if (itemLen < 5) break;
    uint16_t lastH = startH;
    for (int off = 2; off + itemLen <= rspLen; off += itemLen) {
      const uint16_t declH = readLe16(rsp + off);
      lastH = declH;
      if (itemLen == 21) {  // 2B declH + 1B props + 2B valH + 16B UUID
        if (std::memcmp(rsp + off + 5, kMidiCharUuidLe, 16) == 0) {
          valHandle = readLe16(rsp + off + 3);
          break;
        }
      }
    }
    if (lastH == 0xFFFF) break;
    startH = static_cast<uint16_t>(lastH + 1);
  }

  if (valHandle == 0) {
    SDL_Log("ble: %s has no BLE-MIDI characteristic", c.addr.c_str());
    close(fd);
    return false;
  }

  // 3. Optionally read GAP Device Name (0x2A00) if caller has no friendly name yet.
  if (discoveredName.empty() || discoveredName == c.addr) {
    uint8_t req[7];
    req[0] = kAttReadByTypeReq;
    writeLe16(req + 1, 0x0001);
    writeLe16(req + 3, 0x0040);
    writeLe16(req + 5, 0x2A00);
    if (attExchange(fd, req, 7, rsp, sizeof(rsp), rspLen, mtu, 1000) && rsp[0] == kAttReadByTypeRsp && rspLen >= 4) {
      const int itemLen = rsp[1];
      if (itemLen > 2 && 2 + itemLen <= rspLen) {
        const int nameLen = std::min(kNameMax - 1, itemLen - 2);
        discoveredName.assign(reinterpret_cast<const char*>(rsp + 4), static_cast<size_t>(nameLen));
      }
    }
  }

  // 4. Find CCCD (0x2902) after valHandle and enable notifications if IN is wanted.
  uint16_t cccdHandle = 0;
  if (c.wantIn && valHandle < 0xFFFF) {
    uint8_t req[5];
    req[0] = kAttFindInfoReq;
    writeLe16(req + 1, static_cast<uint16_t>(valHandle + 1));
    writeLe16(req + 3, static_cast<uint16_t>(std::min<int>(0xFFFF, valHandle + 6)));
    if (attExchange(fd, req, 5, rsp, sizeof(rsp), rspLen, mtu, 1500) && rsp[0] == kAttFindInfoRsp && rspLen >= 6) {
      if (rsp[1] == 0x01) {  // 16-bit UUID pairs
        for (int off = 2; off + 4 <= rspLen; off += 4) {
          if (readLe16(rsp + off + 2) == 0x2902) {
            cccdHandle = readLe16(rsp + off);
            break;
          }
        }
      }
    }
    if (cccdHandle == 0) cccdHandle = static_cast<uint16_t>(valHandle + 1);

    for (int attempt = 0; attempt < 2; ++attempt) {
      uint8_t wreq[5] = {kAttWriteReq, 0, 0, 0x01, 0x00};
      writeLe16(wreq + 1, cccdHandle);
      if (attExchange(fd, wreq, 5, rsp, sizeof(rsp), rspLen, mtu, 1500)) {
        if (rsp[0] == kAttWriteRsp) break;
        if (rsp[0] == kAttErrorRsp && rspLen >= 5 && !upgradedSec &&
            (rsp[4] == 0x05 || rsp[4] == 0x0F || rsp[4] == 0x0C)) {
          upgradedSec = true;
          BtSecurity sec{kBtSecurityMedium, 0};
          setsockopt(fd, kSolBluetooth, kBtSecurity, &sec, sizeof(sec));
          usleep(250000);
          continue;
        }
      }
      break;
    }
  }

  c.fd = fd;
  c.mtu = mtu;
  c.midiValHandle = valHandle;
  c.midiCccdHandle = cccdHandle;
  c.parser.reset();
  SDL_Log("ble: connected %s (mtu=%u val=0x%04x cccd=0x%04x in=%d out=%d)", c.addr.c_str(), mtu, valHandle, cccdHandle,
          c.wantIn ? 1 : 0, c.wantOut ? 1 : 0);
  return true;
}

void onParsedBleMidi(const mt::MidiMsg& m, void*) {
  // Real-time bytes (0xF8..0xFF) are not queued per hw::ble contract.
  if (m.status >= 0xF8 && m.status != 0xFA && m.status != 0xFB && m.status != 0xFC) return;
  if (!gBleInRing.push(m)) gDropsIn.fetch_add(1, std::memory_order_relaxed);
}

void bleWorkerLoop() {
  BlePeerConn conns[2];  // up to 2 peers (or 1 shared peer when IN == OUT)
  uint32_t appliedSeq = 0xFFFFFFFFu;

  auto publishStates = [&]() {
    bool inUp = false, outUp = false;
    for (const auto& c : conns) {
      if (c.fd >= 0) {
        if (c.wantIn) inUp = true;
        if (c.wantOut) outUp = true;
      }
    }
    const bool prevIn = gBleActive[0].exchange(inUp, std::memory_order_acq_rel);
    const bool prevOut = gBleActive[1].exchange(outUp, std::memory_order_acq_rel);
    if (inUp && !prevIn) gConnects.fetch_add(1, std::memory_order_relaxed);
    if (outUp && !prevOut) gFresh.store(true, std::memory_order_release);
    if (gOutIsBle.load(std::memory_order_relaxed)) {
      gReady.store(outUp, std::memory_order_release);
    }
  };

  while (gBleThreadRun.load(std::memory_order_relaxed)) {
    if (gScanPause.load(std::memory_order_acquire)) {
      gScanPausedAck.store(true, std::memory_order_release);
      usleep(20000);
      continue;
    }
    gScanPausedAck.store(false, std::memory_order_relaxed);

    // Reload target BLE slots when setActive() changed configuration.
    const uint32_t seq = gConfigSeq.load(std::memory_order_acquire);
    if (seq != appliedSeq) {
      appliedSeq = seq;
      std::string inAddr, outAddr;
      uint8_t inT = 0, outT = 0;
      bool inBle = false, outBle = false;
      {
        std::lock_guard<std::mutex> lk(gStateMutex);
        inBle = gSlotIsBle[0] && !gSelected[0].empty();
        outBle = gSlotIsBle[1] && !gSelected[1].empty();
        inAddr = inBle ? gSelected[0] : "";
        outAddr = outBle ? gSelected[1] : "";
        inT = gSelType[0];
        outT = gSelType[1];
      }

      // Close existing connections cleanly before re-assigning targets.
      for (auto& c : conns) {
        c.closeConn();
        c.addr.clear();
        c.wantIn = c.wantOut = false;
        c.nextRetryMs = 0;
      }
      gBleOutRing.clear();

      if (inBle && outBle && inAddr == outAddr) {
        conns[0].addr = inAddr;
        conns[0].addrType = inT;
        conns[0].wantIn = true;
        conns[0].wantOut = true;
      } else {
        if (inBle) {
          conns[0].addr = inAddr;
          conns[0].addrType = inT;
          conns[0].wantIn = true;
        }
        if (outBle) {
          conns[1].addr = outAddr;
          conns[1].addrType = outT;
          conns[1].wantOut = true;
        }
      }
      publishStates();
    }

    // Attempt reconnects for any disconnected BLE targets.
    const uint32_t now = SDL_GetTicks();
    for (auto& c : conns) {
      if (c.addr.empty() || c.fd >= 0) continue;
      if (!SDL_TICKS_PASSED(now, c.nextRetryMs)) continue;
      if (!ensureHciUp()) {
        c.nextRetryMs = SDL_GetTicks() + 4000;
        continue;
      }
      std::string label;
      {
        std::lock_guard<std::mutex> lk(gStateMutex);
        label = c.wantIn ? gLabels[0] : gLabels[1];
      }
      if (connectBlePeer(c, label)) {
        if (!label.empty()) {
          std::lock_guard<std::mutex> lk(gStateMutex);
          if (c.wantIn && (gLabels[0].empty() || gLabels[0] == c.addr)) gLabels[0] = label;
          if (c.wantOut && (gLabels[1].empty() || gLabels[1] == c.addr)) gLabels[1] = label;
        }
        publishStates();
      } else {
        c.nextRetryMs = SDL_GetTicks() + 2500;
      }
    }

    // Poll wakeup eventfd + any active L2CAP ATT sockets.
    struct pollfd pfds[3]{};
    int nfds = 0;
    int wakeIdx = -1, connIdx[2] = {-1, -1};
    if (gWakeFd >= 0) {
      wakeIdx = nfds;
      pfds[nfds++] = {gWakeFd, POLLIN, 0};
    }
    for (int i = 0; i < 2; ++i) {
      if (conns[i].fd >= 0) {
        connIdx[i] = nfds;
        pfds[nfds++] = {conns[i].fd, POLLIN, 0};
      }
    }

    const int pr = poll(pfds, static_cast<nfds_t>(nfds), 150);
    if (pr < 0 && errno != EINTR) continue;

    if (wakeIdx >= 0 && (pfds[wakeIdx].revents & POLLIN)) {
      uint64_t val = 0;
      (void)read(gWakeFd, &val, sizeof(val));
    }

    // Handle incoming ATT notifications / peer MTU requests / disconnects.
    for (int i = 0; i < 2; ++i) {
      if (connIdx[i] < 0) continue;
      const short rev = pfds[connIdx[i]].revents;
      if (rev & (POLLERR | POLLHUP | POLLNVAL)) {
        SDL_Log("ble: %s disconnected", conns[i].addr.c_str());
        conns[i].closeConn();
        conns[i].nextRetryMs = SDL_GetTicks() + 1500;
        publishStates();
        continue;
      }
      if (rev & POLLIN) {
        uint8_t buf[260];
        const ssize_t n = recv(conns[i].fd, buf, sizeof(buf), MSG_DONTWAIT);
        if (n <= 0) {
          if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) {
            SDL_Log("ble: %s recv closed", conns[i].addr.c_str());
            conns[i].closeConn();
            conns[i].nextRetryMs = SDL_GetTicks() + 1500;
            publishStates();
          }
          continue;
        }
        if (buf[0] == kAttHandleNotify && n > 3 && readLe16(buf + 1) == conns[i].midiValHandle) {
          if (conns[i].wantIn) conns[i].parser.feed(buf + 3, static_cast<int>(n - 3), onParsedBleMidi, nullptr);
        } else if (buf[0] == kAttMtuReq && n >= 3) {
          conns[i].mtu = static_cast<uint16_t>(std::clamp<int>(readLe16(buf + 1), 23, 247));
          uint8_t mRsp[3] = {kAttMtuRsp, 0, 0};
          writeLe16(mRsp + 1, conns[i].mtu);
          (void)send(conns[i].fd, mRsp, 3, MSG_NOSIGNAL);
        }
      }
    }

    // Drain BLE OUT ring -> pack via mt::blePack() -> send ATT Write Command (0x52).
    BlePeerConn* outConn = nullptr;
    for (auto& c : conns) {
      if (c.fd >= 0 && c.wantOut && c.midiValHandle != 0) {
        outConn = &c;
        break;
      }
    }
    if (outConn) {
      mt::TimedMsg batch[16];
      int count = 0;
      while (count < 16 && gBleOutRing.pop(batch[count])) ++count;
      int pos = 0;
      while (pos < count && outConn->fd >= 0) {
        uint8_t pkt[256];
        const int cap = std::clamp<int>(outConn->mtu - 3, 20, 244);
        int taken = 0;
        const int packed = mt::blePack(batch + pos, count - pos, pkt + 3, cap, taken);
        if (taken <= 0) break;
        pos += taken;
        if (packed > 0) {
          pkt[0] = kAttWriteCmd;
          writeLe16(pkt + 1, outConn->midiValHandle);
          if (send(outConn->fd, pkt, 3 + packed, MSG_NOSIGNAL) < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
              outConn->closeConn();
              outConn->nextRetryMs = SDL_GetTicks() + 1500;
              publishStates();
            } else {
              gDropsOut.fetch_add(1, std::memory_order_relaxed);
            }
          }
        }
      }
    }
  }

  for (auto& c : conns) c.closeConn();
  gBleActive[0].store(false, std::memory_order_release);
  gBleActive[1].store(false, std::memory_order_release);
  if (gOutIsBle.load(std::memory_order_relaxed)) gReady.store(false, std::memory_order_release);
}

void startBleWorker() {
  if (gBleThreadRun.load(std::memory_order_relaxed)) return;
  if (gWakeFd < 0) gWakeFd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
  gBleThreadRun.store(true, std::memory_order_release);
  gBleThread = std::thread(bleWorkerLoop);
}

void stopBleWorker() {
  if (!gBleThreadRun.exchange(false, std::memory_order_acq_rel)) return;
  wakeBleWorker();
  if (gBleThread.joinable()) gBleThread.join();
  if (gWakeFd >= 0) {
    close(gWakeFd);
    gWakeFd = -1;
  }
}

// --- Native BLE-MIDI Active Scan via HCI LE Meta Events (~2.8 s) ---
struct ScanEntry {
  uint8_t addrType = kBleTypeRandom;
  bool hasMidiUuid = false;
  std::string name;
};

void parseAdPayload(const uint8_t* data, int len, ScanEntry& e) {
  int i = 0;
  while (i < len) {
    const int adLen = data[i];
    if (adLen == 0 || i + 1 + adLen > len) break;
    const uint8_t adType = data[i + 1];
    const uint8_t* val = data + i + 2;
    const int vlen = adLen - 1;
    if ((adType == 0x06 || adType == 0x07) && vlen >= 16) {
      for (int off = 0; off + 16 <= vlen; off += 16) {
        if (std::memcmp(val + off, kMidiServiceUuidLe, 16) == 0) e.hasMidiUuid = true;
      }
    } else if ((adType == 0x09 || adType == 0x08) && vlen > 0) {
      if (adType == 0x09 || e.name.empty()) {
        std::string nm;
        nm.reserve(static_cast<size_t>(std::min(vlen, kNameMax - 1)));
        for (int k = 0; k < vlen && static_cast<int>(nm.size()) < kNameMax - 1; ++k) {
          if (val[k] >= 32 && val[k] < 127) nm.push_back(static_cast<char>(val[k]));
        }
        if (!nm.empty()) e.name = nm;
      }
    }
    i += 1 + adLen;
  }
}

int scanBleMidi(Found* out, int max) {
  if (max <= 0 || !ensureHciUp()) return 0;

  // Pause background connect attempts while scanning so the XR829 radio isn't busy initiating.
  if (gBleThreadRun.load(std::memory_order_relaxed)) {
    gScanPause.store(true, std::memory_order_release);
    wakeBleWorker();
    const uint32_t t0 = SDL_GetTicks();
    while (!gScanPausedAck.load(std::memory_order_acquire) && SDL_GetTicks() - t0 < 800) usleep(10000);
  }
  struct ResumeGuard {
    ~ResumeGuard() {
      gScanPause.store(false, std::memory_order_release);
      wakeBleWorker();
    }
  } resumeGuard;

  int fd = socket(kAfBluetooth, SOCK_RAW | SOCK_CLOEXEC, kBtProtoHci);
  if (fd < 0) return 0;

  SockAddrHci addr{};
  addr.hci_family = kAfBluetooth;
  addr.hci_dev = 0;
  if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
    close(fd);
    return 0;
  }

  HciFilter flt{};
  flt.type_mask = (1u << 0x04);  // HCI_EVENT_PKT
  flt.event_mask[0] = (1u << 0x0E) | (1u << 0x0F);
  flt.event_mask[1] = (1u << (0x3E - 32));  // EVT_LE_META_EVENT (0x3E)
  setsockopt(fd, kSolHci, kHciFilter, &flt, sizeof(flt));

  // Stop any stale scan, configure active scan (30ms interval / 30ms window), then enable.
  const uint8_t scanOff[2] = {0x00, 0x00};
  (void)sendHciCmd(fd, 0x08, 0x000C, scanOff, 2);

  const uint8_t scanParams[7] = {
      0x01,        // Active scanning (requests SCAN_RSP for device names!)
      0x30, 0x00,  // Interval 30 ms
      0x30, 0x00,  // Window 30 ms
      0x00,        // Own address type: Public
      0x00         // Accept all advertisements
  };
  (void)sendHciCmd(fd, 0x08, 0x000B, scanParams, 7);

  const uint8_t scanOn[2] = {0x01, 0x00};  // Enable = 1, Filter Duplicates = 0 (to receive SCAN_RSP too!)
  if (!sendHciCmd(fd, 0x08, 0x000C, scanOn, 2)) {
    close(fd);
    return 0;
  }

  std::map<std::string, ScanEntry> seen;
  const uint32_t deadline = SDL_GetTicks() + 2800;
  while (!SDL_TICKS_PASSED(SDL_GetTicks(), deadline)) {
    struct pollfd pfd{fd, POLLIN, 0};
    if (poll(&pfd, 1, 100) <= 0) continue;
    uint8_t ev[512];
    const ssize_t n = read(fd, ev, sizeof(ev));
    if (n < 6 || ev[0] != 0x04 || ev[1] != 0x3E || ev[3] != 0x02) continue;
    const int numReports = ev[4];
    int p = 5;
    for (int r = 0; r < numReports && p + 10 <= n; ++r) {
      const uint8_t aType = ev[p + 1];
      const std::string mac = formatMac(ev + p + 2);
      const int dlen = ev[p + 8];
      if (p + 9 + dlen + 1 > n) break;
      auto& entry = seen[mac];
      entry.addrType = (aType == 0) ? kBleTypePublic : kBleTypeRandom;
      parseAdPayload(ev + p + 9, dlen, entry);
      p += 10 + dlen;
    }
  }

  (void)sendHciCmd(fd, 0x08, 0x000C, scanOff, 2);
  close(fd);

  int count = 0;
  for (const auto& [mac, entry] : seen) {
    if (!entry.hasMidiUuid || count >= max) continue;
    auto& f = out[count++];
    std::snprintf(f.addr, sizeof(f.addr), "%s", mac.c_str());
    f.type = entry.addrType;
    std::snprintf(f.name, sizeof(f.name), "%s", entry.name.empty() ? mac.c_str() : entry.name.c_str());
    SDL_Log("ble: scan found BLE-MIDI '%s' (%s, type=0x%02x)", f.name, f.addr, f.type);
  }
  return count;
}

}  // namespace

// --- Public hw::ble API ---
void begin() {
  std::lock_guard<std::mutex> lk(gStateMutex);
  refreshUsbLocked();
  if ((gSlotIsBle[0] && !gSelected[0].empty()) || (gSlotIsBle[1] && !gSelected[1].empty())) {
    startBleWorker();
    wakeBleWorker();
  }
}

void end() {
  stopBleWorker();
  std::lock_guard<std::mutex> lk(gStateMutex);
  if (gSeqFd >= 0) {
    close(gSeqFd);
    gSeqFd = -1;
  }
  gUsbActive[0] = gUsbActive[1] = false;
  gBleActive[0].store(false, std::memory_order_release);
  gBleActive[1].store(false, std::memory_order_release);
  gReady.store(false, std::memory_order_release);
}

bool running() { return gSeqFd >= 0 || gBleThreadRun.load(std::memory_order_relaxed); }

bool wanted() {
  std::lock_guard<std::mutex> lk(gStateMutex);
  return !gSelected[0].empty() || !gSelected[1].empty();
}

State state(Slot s) {
  const int i = static_cast<int>(s);
  std::lock_guard<std::mutex> lk(gStateMutex);
  if (gSelected[i].empty()) return State::Off;
  if (gSlotIsBle[i]) {
    if (gBleActive[i].load(std::memory_order_acquire)) return State::Connected;
    return gBleThreadRun.load(std::memory_order_relaxed) ? State::Searching : State::Off;
  }
  if (gUsbActive[i]) return State::Connected;
  return gSeqFd >= 0 ? State::Searching : State::Off;
}

const char* name(Slot s) {
  static std::string snap[2];
  const int i = static_cast<int>(s);
  std::lock_guard<std::mutex> lk(gStateMutex);
  const bool up = gSlotIsBle[i] ? gBleActive[i].load(std::memory_order_acquire) : gUsbActive[i];
  if (!up) return "";
  snap[i] = gLabels[i];
  return snap[i].c_str();
}

int scan(Found* out, int max) {
  int count = 0;
  {
    std::lock_guard<std::mutex> lk(gStateMutex);
    if (openSeqPort()) {
      forSeqPorts([&](const Found& d, const auto&) {
        if (count < max) out[count++] = d;
      });
    }
  }
  if (count < max) {
    count += scanBleMidi(out + count, max - count);
  }
  return count;
}

void setActive(const char* ia, uint8_t inType, const char* in, const char* oa, uint8_t outType, const char* on) {
  bool needBleWorker = false;
  bool bleChanged = false;
  {
    std::lock_guard<std::mutex> lk(gStateMutex);
    for (int i = 0; i < 2; ++i) {
      const char* a = i ? oa : ia;
      const uint8_t t = i ? outType : inType;
      const char* lbl = i ? on : in;
      const std::string addrStr = (a && *a) ? a : "";
      const bool nowBle = !addrStr.empty() && isBleType(t);
      const bool changed = (gSelected[i] != addrStr) || (gSlotIsBle[i] != nowBle) || (gSelType[i] != t);
      if (changed) {
        if (!gSlotIsBle[i] && gUsbActive[i]) seqSubscribe(i, gSeqPeers[i], false);
        if (gSlotIsBle[i] || nowBle) bleChanged = true;
        gSelected[i] = addrStr;
        gSelType[i] = t;
        gSlotIsBle[i] = nowBle;
        if (!nowBle) gBleActive[i].store(false, std::memory_order_release);
      }
      gLabels[i] = lbl ? lbl : "";
      if (nowBle) needBleWorker = true;
    }
    refreshUsbLocked();
    syncOutReadyLocked();
  }
  if (bleChanged) {
    gConfigSeq.fetch_add(1, std::memory_order_release);
  }
  if (needBleWorker) {
    startBleWorker();
    wakeBleWorker();
  } else if (bleChanged) {
    wakeBleWorker();
  }
}

bool next(mt::MidiMsg& m) {
  static uint32_t lastUsbPoll = 0;
  const uint32_t now = millis();
  if (now - lastUsbPoll >= 2000) {
    lastUsbPoll = now;
    std::lock_guard<std::mutex> lk(gStateMutex);
    if ((!gSlotIsBle[0] && !gSelected[0].empty()) || (!gSlotIsBle[1] && !gSelected[1].empty())) {
      refreshUsbLocked();
    }
  }

  // Drain native BLE MIDI IN queue first.
  if (gBleInRing.pop(m)) return true;

  // Drain ALSA USB MIDI IN events.
  snd_seq_event ev{};
  while (gSeqFd >= 0 && read(gSeqFd, &ev, sizeof(ev)) == sizeof(ev)) {
    if (!gSlotIsBle[0] && gUsbActive[0] && ev.source.client == gSeqPeers[0].client &&
        ev.source.port == gSeqPeers[0].port && decodeSeq(ev, m)) {
      return true;
    }
  }
  return false;
}

bool send(uint64_t us, const uint8_t* b, uint8_t n) {
  if (!gReady.load(std::memory_order_acquire) || !b || n == 0 || n > 3) return false;
  if (b[0] == 0xF8 && !gClockOn.load(std::memory_order_relaxed)) return false;

  if (gOutIsBle.load(std::memory_order_relaxed)) {
    mt::TimedMsg msg{};
    msg.ms = static_cast<uint32_t>(us / 1000ULL);
    msg.len = n;
    for (uint8_t i = 0; i < n; ++i) msg.b[i] = b[i];
    if (!gBleOutRing.push(msg)) {
      gDropsOut.fetch_add(1, std::memory_order_relaxed);
      return false;
    }
    wakeBleWorker();
    return true;
  }

  std::unique_lock<std::mutex> lk(gStateMutex, std::try_to_lock);
  if (lk && !gSlotIsBle[1] && gUsbActive[1]) return outputSeq(b, n);
  if (!lk) gDropsOut.fetch_add(1, std::memory_order_relaxed);
  return false;
}

uint32_t connects() { return gConnects.load(std::memory_order_relaxed); }
bool clock() { return gClockOn.load(std::memory_order_relaxed); }
void setClock(bool on) { gClockOn.store(on, std::memory_order_relaxed); }
bool takeOutFresh() { return gFresh.exchange(false, std::memory_order_acq_rel); }
bool outReady() { return gReady.load(std::memory_order_relaxed); }
uint32_t droppedOut() { return gDropsOut.load(std::memory_order_relaxed); }
uint32_t dropped() { return gDropsIn.load(std::memory_order_relaxed); }
uint32_t stackFree() { return 0; }
uint32_t outStackFree() { return 0; }

}  // namespace hw::ble
