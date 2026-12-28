#include "ota_update.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

namespace brickos {
namespace {

constexpr const char* kCaBundle = "/etc/ssl/certs/ca-certificates.crt";
constexpr const char* kReleasesApiUrl = "https://api.github.com/repos/deemonoise/D-TRK/releases?per_page=8";
constexpr const char* kUpdateTmpPath = "/boot/boot/dtrkos.update.tmp";
constexpr const char* kUpdateFinalPath = "/boot/boot/dtrkos.update";
constexpr const char* kSumsTmpPath = "/tmp/dtrkos-sha256sums.txt";

bool ensureClockValid() {
  time_t now = time(nullptr);
  struct tm tmNow{};
  gmtime_r(&now, &tmNow);
  if (tmNow.tm_year + 1900 >= 2025) return true;

  // Try NTP first (BusyBox ntpd one-shot with a short timeout).
  (void)std::system("ntpd -q -n -p pool.ntp.org -p time.cloudflare.com >/dev/null 2>&1 & "
                    "pid=$!; i=0; while kill -0 $pid 2>/dev/null && [ $i -lt 40 ]; do usleep 100000; i=$((i+1)); done; "
                    "kill $pid 2>/dev/null || true");
  now = time(nullptr);
  gmtime_r(&now, &tmNow);
  if (tmNow.tm_year + 1900 >= 2025) return true;

  // Fallback when UDP/123 is blocked: read HTTP Date header from a plain HTTP endpoint.
  FILE* fp = popen("/usr/bin/curl -sI --connect-timeout 5 --max-time 8 http://clients3.google.com/generate_204 2>/dev/null", "r");
  if (fp) {
    char line[256];
    while (std::fgets(line, sizeof(line), fp)) {
      if (strncasecmp(line, "Date:", 5) == 0) {
        const char* p = line + 5;
        while (*p == ' ' || *p == '\t') ++p;
        // RFC 7231 format: "Mon, 28 Dec 2026 07:35:00 GMT"
        struct tm parsed{};
        if (strptime(p, "%a, %d %b %Y %H:%M:%S", &parsed)) {
          time_t t = timegm(&parsed);
          if (t > 1735689600) {  // >= 2025-01-01
            struct timespec ts{t, 0};
            clock_settime(CLOCK_REALTIME, &ts);
          }
        }
        break;
      }
    }
    pclose(fp);
  }
  now = time(nullptr);
  gmtime_r(&now, &tmNow);
  return tmNow.tm_year + 1900 >= 2025;
}

// Run a binary directly via fork+execv (zero shell expansion / injection).
int runExecCapture(const std::vector<const char*>& argv, std::string& out) {
  out.clear();
  int pipefd[2];
  if (pipe(pipefd) != 0) return -1;
  pid_t pid = fork();
  if (pid < 0) {
    close(pipefd[0]);
    close(pipefd[1]);
    return -1;
  }
  if (pid == 0) {
    close(pipefd[0]);
    dup2(pipefd[1], STDOUT_FILENO);
    close(pipefd[1]);
    int devnull = open("/dev/null", O_WRONLY);
    if (devnull >= 0) {
      dup2(devnull, STDERR_FILENO);
      close(devnull);
    }
    std::vector<char*> args;
    args.reserve(argv.size() + 1);
    for (const char* a : argv) args.push_back(const_cast<char*>(a));
    args.push_back(nullptr);
    execv(args[0], args.data());
    _exit(127);
  }
  close(pipefd[1]);
  char buf[1024];
  ssize_t n;
  while ((n = read(pipefd[0], buf, sizeof(buf))) > 0) {
    out.append(buf, static_cast<size_t>(n));
    if (out.size() > 512 * 1024) break;
  }
  close(pipefd[0]);
  int status = 0;
  waitpid(pid, &status, 0);
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// Minimal JSON helpers for GitHub releases API (handles escaped strings and nested braces cleanly).
size_t skipJsonWs(const std::string& s, size_t i) {
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
  return i;
}

bool parseJsonString(const std::string& s, size_t& i, std::string& out) {
  i = skipJsonWs(s, i);
  if (i >= s.size() || s[i] != '"') return false;
  ++i;
  out.clear();
  while (i < s.size()) {
    char c = s[i++];
    if (c == '"') return true;
    if (c == '\\' && i < s.size()) {
      char e = s[i++];
      if (e == '"' || e == '\\' || e == '/') out.push_back(e);
      else if (e == 'n') out.push_back('\n');
      else if (e == 'r') out.push_back('\r');
      else if (e == 't') out.push_back('\t');
      else out.push_back(e);
    } else {
      out.push_back(c);
    }
  }
  return false;
}

size_t skipJsonValue(const std::string& s, size_t i) {
  i = skipJsonWs(s, i);
  if (i >= s.size()) return i;
  if (s[i] == '"') {
    std::string dummy;
    parseJsonString(s, i, dummy);
    return i;
  }
  if (s[i] == '{' || s[i] == '[') {
    const char openCh = s[i], closeCh = (openCh == '{') ? '}' : ']';
    int depth = 0;
    while (i < s.size()) {
      if (s[i] == '"') {
        std::string dummy;
        parseJsonString(s, i, dummy);
        continue;
      }
      if (s[i] == openCh) ++depth;
      else if (s[i] == closeCh && --depth == 0) return i + 1;
      ++i;
    }
    return s.size();
  }
  while (i < s.size() && s[i] != ',' && s[i] != '}' && s[i] != ']' && s[i] != ' ' && s[i] != '\n' && s[i] != '\r') ++i;
  return i;
}

struct ParsedAsset {
  std::string name;
  std::string url;
  uint64_t size = 0;
};

struct ParsedRelease {
  std::string tag;
  bool draft = false;
  bool prerelease = false;
  std::vector<ParsedAsset> assets;
};

void parseAssetObject(const std::string& s, size_t start, size_t end, ParsedAsset& out) {
  size_t i = skipJsonWs(s, start + 1);
  while (i < end && s[i] != '}') {
    std::string key;
    if (!parseJsonString(s, i, key)) break;
    i = skipJsonWs(s, i);
    if (i >= end || s[i] != ':') break;
    ++i;
    i = skipJsonWs(s, i);
    if (key == "name") {
      parseJsonString(s, i, out.name);
    } else if (key == "browser_download_url") {
      parseJsonString(s, i, out.url);
    } else if (key == "size") {
      size_t vEnd = skipJsonValue(s, i);
      out.size = std::strtoull(s.substr(i, vEnd - i).c_str(), nullptr, 10);
      i = vEnd;
    } else {
      i = skipJsonValue(s, i);
    }
    i = skipJsonWs(s, i);
    if (i < end && s[i] == ',') i = skipJsonWs(s, i + 1);
  }
}

void parseReleaseObject(const std::string& s, size_t start, size_t end, ParsedRelease& out) {
  size_t i = skipJsonWs(s, start + 1);
  while (i < end && s[i] != '}') {
    std::string key;
    if (!parseJsonString(s, i, key)) break;
    i = skipJsonWs(s, i);
    if (i >= end || s[i] != ':') break;
    ++i;
    i = skipJsonWs(s, i);
    if (key == "tag_name") {
      parseJsonString(s, i, out.tag);
    } else if (key == "draft") {
      size_t vEnd = skipJsonValue(s, i);
      out.draft = s.compare(i, 4, "true") == 0;
      i = vEnd;
    } else if (key == "prerelease") {
      size_t vEnd = skipJsonValue(s, i);
      out.prerelease = s.compare(i, 4, "true") == 0;
      i = vEnd;
    } else if (key == "assets" && i < end && s[i] == '[') {
      size_t arrEnd = skipJsonValue(s, i);
      size_t j = skipJsonWs(s, i + 1);
      while (j < arrEnd && s[j] != ']') {
        if (s[j] == '{') {
          size_t objEnd = skipJsonValue(s, j);
          ParsedAsset a;
          parseAssetObject(s, j, objEnd, a);
          if (!a.name.empty()) out.assets.push_back(std::move(a));
          j = objEnd;
        } else {
          j = skipJsonValue(s, j);
        }
        j = skipJsonWs(s, j);
        if (j < arrEnd && s[j] == ',') j = skipJsonWs(s, j + 1);
      }
      i = arrEnd;
    } else {
      i = skipJsonValue(s, i);
    }
    i = skipJsonWs(s, i);
    if (i < end && s[i] == ',') i = skipJsonWs(s, i + 1);
  }
}

struct SemVer {
  int major = 0, minor = 0, patch = 0;
  bool pre = false;
};

SemVer parseSemVer(const std::string& tag) {
  SemVer v;
  size_t i = 0;
  if (i < tag.size() && (tag[i] == 'v' || tag[i] == 'V')) ++i;
  char* end = nullptr;
  v.major = static_cast<int>(std::strtol(tag.c_str() + i, &end, 10));
  if (end && *end == '.') {
    v.minor = static_cast<int>(std::strtol(end + 1, &end, 10));
    if (end && *end == '.') {
      v.patch = static_cast<int>(std::strtol(end + 1, &end, 10));
    }
  }
  v.pre = (end && *end == '-');
  return v;
}

bool isValidHttpsGithubUrl(const std::string& url) {
  return url.rfind("https://github.com/deemonoise/D-TRK/", 0) == 0 ||
         url.rfind("https://objects.githubusercontent.com/", 0) == 0;
}

std::string parseExpectedSha256(const std::string& path, const char* filename) {
  std::ifstream f(path);
  std::string line;
  while (std::getline(f, line)) {
    // Format: "<64-hex>  dtrkos.sqsh" or "<64-hex> *dtrkos.sqsh"
    if (line.size() < 66) continue;
    bool hexOk = true;
    for (int i = 0; i < 64; ++i) {
      if (!std::isxdigit(static_cast<unsigned char>(line[i]))) {
        hexOk = false;
        break;
      }
    }
    if (!hexOk) continue;
    size_t namePos = 64;
    while (namePos < line.size() && (line[namePos] == ' ' || line[namePos] == '\t' || line[namePos] == '*')) ++namePos;
    std::string nm = line.substr(namePos);
    while (!nm.empty() && (nm.back() == '\r' || nm.back() == '\n' || nm.back() == ' ')) nm.pop_back();
    if (nm == filename || (nm.size() > std::strlen(filename) &&
                           nm.compare(nm.size() - std::strlen(filename), std::strlen(filename), filename) == 0 &&
                           nm[nm.size() - std::strlen(filename) - 1] == '/')) {
      std::string h = line.substr(0, 64);
      for (char& c : h) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      return h;
    }
  }
  return "";
}

}  // namespace

const char* currentOsVersion() {
#ifdef DTRK_OS_VERSION
  return DTRK_OS_VERSION;
#else
  return "v2.5.0";
#endif
}

bool isNewerVersion(const std::string& remoteTag, const std::string& localTag) {
  const SemVer r = parseSemVer(remoteTag);
  const SemVer l = parseSemVer(localTag);
  if (r.major != l.major) return r.major > l.major;
  if (r.minor != l.minor) return r.minor > l.minor;
  if (r.patch != l.patch) return r.patch > l.patch;
  // Release (pre=false) is newer than pre-release (pre=true, e.g. v2.5.0-dev -> v2.5.0)
  return !r.pre && l.pre;
}

bool checkLatestOtaRelease(OtaRelease& out, std::string* errOut) {
  out = {};
  ensureClockValid();

  std::string body;
  const int rc = runExecCapture(
      {"/usr/bin/curl", "-fsSL", "--cacert", kCaBundle, "--connect-timeout", "10", "--max-time", "20", "-H",
       "User-Agent: D-TRK-OS", "-H", "Accept: application/vnd.github+json", kReleasesApiUrl},
      body);
  if (rc != 0 || body.empty()) {
    if (errOut) *errOut = "GITHUB UNREACHABLE";
    return false;
  }

  size_t i = skipJsonWs(body, 0);
  if (i >= body.size() || body[i] != '[') {
    if (errOut) *errOut = "BAD GITHUB REPLY";
    return false;
  }
  i = skipJsonWs(body, i + 1);
  while (i < body.size() && body[i] != ']') {
    if (body[i] == '{') {
      size_t objEnd = skipJsonValue(body, i);
      ParsedRelease rel;
      parseReleaseObject(body, i, objEnd, rel);
      i = objEnd;
      if (!rel.draft && !rel.prerelease && !rel.tag.empty()) {
        std::string sqshUrl, sumsUrl;
        uint64_t sqshSize = 0;
        for (const auto& a : rel.assets) {
          if (a.name == "dtrkos.sqsh" && isValidHttpsGithubUrl(a.url)) {
            sqshUrl = a.url;
            sqshSize = a.size;
          } else if (a.name == "SHA256SUMS" && isValidHttpsGithubUrl(a.url)) {
            sumsUrl = a.url;
          }
        }
        if (!sqshUrl.empty()) {
          out.tag = rel.tag;
          out.sqshUrl = sqshUrl;
          out.sumsUrl = sumsUrl;
          out.sqshSize = sqshSize;
          return true;
        }
      }
    } else {
      i = skipJsonValue(body, i);
    }
    i = skipJsonWs(body, i);
    if (i < body.size() && body[i] == ',') i = skipJsonWs(body, i + 1);
  }

  if (errOut) *errOut = "NO DTRKOS.SQSH IN RELEASES";
  return false;
}

bool downloadAndStageOta(const OtaRelease& rel,
                         const std::function<void(uint32_t done, uint32_t total)>& onProgress,
                         std::string* errOut) {
  if (!isValidHttpsGithubUrl(rel.sqshUrl)) {
    if (errOut) *errOut = "INVALID UPDATE URL";
    return false;
  }

  // Ensure /boot is mounted writable and has enough free space.
  (void)std::system("mount -o remount,rw /boot 2>/dev/null || true");
  struct statvfs vfs{};
  if (statvfs("/boot", &vfs) == 0) {
    const uint64_t freeBytes = static_cast<uint64_t>(vfs.f_bavail) * vfs.f_frsize;
    const uint64_t needed = (rel.sqshSize > 0 ? rel.sqshSize : 20u * 1024u * 1024u) + 4u * 1024u * 1024u;
    if (freeBytes < needed) {
      if (errOut) *errOut = "BOOT PARTITION FULL";
      return false;
    }
  }

  // Download SHA256SUMS first (if present in the release).
  std::string expectedSha;
  if (!rel.sumsUrl.empty() && isValidHttpsGithubUrl(rel.sumsUrl)) {
    unlink(kSumsTmpPath);
    std::string dummy;
    const int sRc = runExecCapture(
        {"/usr/bin/curl", "-fsSL", "--cacert", kCaBundle, "--connect-timeout", "10", "--max-time", "20", "-H",
         "User-Agent: D-TRK-OS", "-o", kSumsTmpPath, rel.sumsUrl.c_str()},
        dummy);
    if (sRc == 0) expectedSha = parseExpectedSha256(kSumsTmpPath, "dtrkos.sqsh");
    unlink(kSumsTmpPath);
  }

  unlink(kUpdateTmpPath);
  pid_t pid = fork();
  if (pid < 0) {
    if (errOut) *errOut = "FORK FAILED";
    return false;
  }
  if (pid == 0) {
    int devnull = open("/dev/null", O_RDWR);
    if (devnull >= 0) {
      dup2(devnull, STDIN_FILENO);
      dup2(devnull, STDOUT_FILENO);
      dup2(devnull, STDERR_FILENO);
      close(devnull);
    }
    const char* argv[] = {"/usr/bin/curl", "-fL", "--cacert", kCaBundle, "--connect-timeout", "15",
                          "--retry", "2", "--max-time", "300", "-H", "User-Agent: D-TRK-OS",
                          "-o", kUpdateTmpPath, rel.sqshUrl.c_str(), nullptr};
    execv(argv[0], const_cast<char* const*>(argv));
    _exit(127);
  }

  const uint32_t total = static_cast<uint32_t>(std::min<uint64_t>(rel.sqshSize, 0xFFFFFFFFu));
  int status = 0;
  while (true) {
    pid_t r = waitpid(pid, &status, WNOHANG);
    struct stat st{};
    const uint32_t done = (stat(kUpdateTmpPath, &st) == 0 && st.st_size > 0)
                              ? static_cast<uint32_t>(st.st_size)
                              : 0u;
    if (onProgress) onProgress(done, total);
    if (r == pid) break;
    if (r < 0) break;
    usleep(120000);
  }

  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    unlink(kUpdateTmpPath);
    if (errOut) *errOut = "DOWNLOAD FAILED";
    return false;
  }

  struct stat st{};
  if (stat(kUpdateTmpPath, &st) != 0 || st.st_size < 1024 * 1024 ||
      (rel.sqshSize > 0 && static_cast<uint64_t>(st.st_size) != rel.sqshSize)) {
    unlink(kUpdateTmpPath);
    if (errOut) *errOut = "SIZE MISMATCH";
    return false;
  }

  // Verify squashfs magic ("hsqs" little-endian) before staging.
  {
    std::ifstream f(kUpdateTmpPath, std::ios::binary);
    char magic[4]{};
    f.read(magic, 4);
    if (!f || std::memcmp(magic, "hsqs", 4) != 0) {
      unlink(kUpdateTmpPath);
      if (errOut) *errOut = "BAD SQUASHFS HEADER";
      return false;
    }
  }

  // Verify SHA-256 against SHA256SUMS if available.
  if (!expectedSha.empty()) {
    std::string sumOut;
    const int hRc = runExecCapture({"/usr/bin/sha256sum", kUpdateTmpPath}, sumOut);
    if (hRc != 0 || sumOut.size() < 64) {
      // BusyBox sha256sum may live at /bin/sha256sum
      sumOut.clear();
      const int hRc2 = runExecCapture({"/bin/sha256sum", kUpdateTmpPath}, sumOut);
      if (hRc2 != 0 || sumOut.size() < 64) {
        unlink(kUpdateTmpPath);
        if (errOut) *errOut = "SHA256 TOOL ERR";
        return false;
      }
    }
    std::string actual = sumOut.substr(0, 64);
    for (char& c : actual) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (actual != expectedSha) {
      unlink(kUpdateTmpPath);
      if (errOut) *errOut = "SHA256 MISMATCH";
      return false;
    }
  }

  if (rename(kUpdateTmpPath, kUpdateFinalPath) != 0) {
    unlink(kUpdateTmpPath);
    if (errOut) *errOut = "STAGE RENAME FAILED";
    return false;
  }
  sync();
  return true;
}

}  // namespace brickos
