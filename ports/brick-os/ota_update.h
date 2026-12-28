#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace brickos {

struct OtaRelease {
  std::string tag;       // e.g. "v2.5.0"
  std::string sqshUrl;   // direct browser_download_url for dtrkos.sqsh
  std::string sumsUrl;   // optional SHA256SUMS url from the same release
  uint64_t sqshSize = 0; // expected size in bytes from GitHub API
};

// Returns the compiled/installed D-TRK OS version tag (e.g. "v2.5.0").
const char* currentOsVersion();

// Returns true if remoteTag is strictly newer than localTag (semver comparison; "-dev" is older than release).
bool isNewerVersion(const std::string& remoteTag, const std::string& localTag);

// Queries GitHub Releases for deemonoise/D-TRK and returns the newest release containing dtrkos.sqsh.
bool checkLatestOtaRelease(OtaRelease& out, std::string* errOut = nullptr);

// Downloads dtrkos.sqsh to /boot/boot/dtrkos.update.tmp with live progress, verifies size, squashfs
// magic ("hsqs"), and SHA-256 against SHA256SUMS (when published), then atomically stages
// /boot/boot/dtrkos.update so initramfs verifies and activates it on reboot.
bool downloadAndStageOta(const OtaRelease& rel,
                         const std::function<void(uint32_t done, uint32_t total)>& onProgress,
                         std::string* errOut = nullptr);

}  // namespace brickos
