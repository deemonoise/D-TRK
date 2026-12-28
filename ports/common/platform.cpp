#include <FS.h>

#include <cstdlib>
#include <cstring>
#include <fstream>

#include "link/link.h"
#include "link/synth_fw.h"
#include "offline_render.h"
#include "rg351v/port_profile.h"
#include "storage/crashlog.h"
#include "synth.h"
namespace slink {
// Local filesystem and renderer do not require an external synth handshake.
bool synthUp() { return true; }
const char* synthFw() { return audio::synthFw(); }
uint32_t bootId() { return 1; }
bool request(mt::link::Msg t, const uint8_t* p, int n, mt::link::Msg replyType, uint8_t* reply, int& len,
             uint32_t) {
  if (t != replyType) return false;
  len = brick::renderRequest(t, p, n, reply);
  return len > 0;
}
bool requestLong(mt::link::Msg t, const uint8_t* p, int n, uint8_t* r, int& len, ProgressFn, void*,
                 uint32_t) {
  return request(t, p, n, t, r, len);
}
}  // namespace slink
namespace synthfw {
Result update(const char*, uint8_t& reason, uint32_t& bytes, ProgressFn, void*) {
  reason = uint8_t(mt::link::FwResult::BadImage);
  bytes = 0;
  return Result::Rejected;
}
const char* rejectText(uint8_t) { return "USE GITHUB / PORTMASTER"; }
bool rebooted(uint32_t) { return false; }
}  // namespace synthfw
namespace storage {
const char* firmwareRev() {
  const char* dev = std::getenv("DTRK_DEVICE");
  if (dev) {
    if (std::strcmp(dev, "steamdeck") == 0) return "D-TRK Steam Deck";
    if (std::strcmp(dev, "linux-x64") == 0) return "D-TRK Linux x64";
  }
  if (rg351v::selected()) return "D-TRK RG351V";
#if defined(DTRK_BRICK_OS)
  return "D-TRK OS " DTRK_OS_VERSION;
#elif defined(__SWITCH__)
  return "D-TRK Switch";
#elif defined(__x86_64__) || defined(_M_X64)
  if (std::getenv("SteamDeck")) return "D-TRK Steam Deck";
  return "D-TRK Linux x64";
#else
  return "D-TRK Brick";
#endif
}
const char* lastResetText() { return "APP START"; }
bool appendCpuProfile(const char* head, const audio::Profile& profile) {
  std::ofstream out(fs::resolve("/diag/cpuprof.txt"), std::ios::app);
  out << head << "Peak " << profile.peakUs << " us\n";
  for (int i = 0; i < audio::kProfStages; ++i)
    out << mt::Synth::profName(i) << " " << profile.us[i] << " us\n";
  return bool(out);
}
}  // namespace storage
