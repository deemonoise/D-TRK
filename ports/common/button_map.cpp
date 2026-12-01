#include "button_map.h"
#include "FS.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace brick {
namespace {

std::string_view trim(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
  return s;
}

std::string toLower(std::string_view s) {
  std::string out(s);
  for (char& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return out;
}

bool parseUint8(std::string_view text, uint8_t& out) {
  if (text.empty()) return false;
  unsigned value = 0;
  for (char ch : text) {
    if (ch < '0' || ch > '9') return false;
    value = value * 10u + static_cast<unsigned>(ch - '0');
    if (value > 255u) return false;
  }
  out = static_cast<uint8_t>(value);
  return true;
}

bool parseBoolFlag(std::string_view value, bool& out) {
  const std::string low = toLower(trim(value));
  if (low == "1" || low == "true" || low == "on" || low == "yes") {
    out = true;
    return true;
  }
  if (low == "0" || low == "false" || low == "off" || low == "no") {
    out = false;
    return true;
  }
  return false;
}

}  // namespace

const char* buttonKey(Button b) {
  switch (b) {
    case Button::Up: return "up";
    case Button::Down: return "down";
    case Button::Left: return "left";
    case Button::Right: return "right";
    case Button::A: return "a";
    case Button::B: return "b";
    case Button::X: return "x";
    case Button::Y: return "y";
    case Button::L1: return "l1";
    case Button::R1: return "r1";
    case Button::L2: return "l2";
    case Button::R2: return "r2";
    case Button::Select: return "select";
    case Button::Start: return "start";
    default: return "";
  }
}

const char* buttonLabel(Button b) {
  switch (b) {
    case Button::Up: return "UP";
    case Button::Down: return "DOWN";
    case Button::Left: return "LEFT";
    case Button::Right: return "RIGHT";
    case Button::A: return "A";
    case Button::B: return "B";
    case Button::X: return "X";
    case Button::Y: return "Y";
    case Button::L1: return "L1";
    case Button::R1: return "R1";
    case Button::L2: return "L2";
    case Button::R2: return "R2";
    case Button::Select: return "SELECT";
    case Button::Start: return "START";
    default: return "?";
  }
}

const char* buttonShortLabel(Button b) {
  switch (b) {
    case Button::Up: return "UP";
    case Button::Down: return "DN";
    case Button::Left: return "LT";
    case Button::Right: return "RT";
    case Button::A: return "A";
    case Button::B: return "B";
    case Button::X: return "X";
    case Button::Y: return "Y";
    case Button::L1: return "L1";
    case Button::R1: return "R1";
    case Button::L2: return "L2";
    case Button::R2: return "R2";
    case Button::Select: return "SL";
    case Button::Start: return "ST";
    default: return "?";
  }
}

bool parseButtonKey(std::string_view text, Button& out) {
  const std::string key = toLower(trim(text));
  if (key == "up" || key == "dpup") { out = Button::Up; return true; }
  if (key == "down" || key == "dpdown") { out = Button::Down; return true; }
  if (key == "left" || key == "dpleft") { out = Button::Left; return true; }
  if (key == "right" || key == "dpright") { out = Button::Right; return true; }
  if (key == "a") { out = Button::A; return true; }
  if (key == "b") { out = Button::B; return true; }
  if (key == "x") { out = Button::X; return true; }
  if (key == "y") { out = Button::Y; return true; }
  if (key == "l1" || key == "lb" || key == "leftshoulder") { out = Button::L1; return true; }
  if (key == "r1" || key == "rb" || key == "rightshoulder") { out = Button::R1; return true; }
  if (key == "l2" || key == "lt" || key == "lefttrigger") { out = Button::L2; return true; }
  if (key == "r2" || key == "rt" || key == "righttrigger") { out = Button::R2; return true; }
  if (key == "select" || key == "back") { out = Button::Select; return true; }
  if (key == "start") { out = Button::Start; return true; }
  return false;
}

bool parseBinding(std::string_view text, Binding& out) {
  const std::string token = toLower(trim(text));
  if (token.empty() || token == "none" || token == "unbound" || token == "-") {
    out = {};
    return true;
  }
  if (token[0] == 'b') {
    uint8_t id = 0;
    if (!parseUint8(std::string_view(token).substr(1), id)) return false;
    out = {Binding::Kind::Button, id, 0};
    return true;
  }
  if (token[0] == 'h') {
    const std::size_t dot = token.find('.');
    if (dot == std::string::npos || dot <= 1 || dot + 1 >= token.size()) return false;
    uint8_t hat = 0;
    if (!parseUint8(std::string_view(token).substr(1, dot - 1), hat)) return false;
    const std::string_view dir = std::string_view(token).substr(dot + 1);
    int8_t mask = 0;
    if (dir == "1" || dir == "up") mask = 1;
    else if (dir == "2" || dir == "right") mask = 2;
    else if (dir == "4" || dir == "down") mask = 4;
    else if (dir == "8" || dir == "left") mask = 8;
    else return false;
    out = {Binding::Kind::Hat, hat, mask};
    return true;
  }
  // Axis: accept both "a0+"/"a0-" and SDL gamecontrollerdb style "+a0"/"-a0".
  if (token[0] == 'a' && token.size() >= 3 && (token.back() == '+' || token.back() == '-')) {
    uint8_t axis = 0;
    if (!parseUint8(std::string_view(token).substr(1, token.size() - 2), axis)) return false;
    out = {Binding::Kind::Axis, axis, static_cast<int8_t>(token.back() == '+' ? 1 : -1)};
    return true;
  }
  if ((token[0] == '+' || token[0] == '-') && token.size() >= 3 && token[1] == 'a') {
    uint8_t axis = 0;
    if (!parseUint8(std::string_view(token).substr(2), axis)) return false;
    out = {Binding::Kind::Axis, axis, static_cast<int8_t>(token[0] == '+' ? 1 : -1)};
    return true;
  }
  return false;
}

std::string formatBinding(Binding binding) {
  char buf[24];
  switch (binding.kind) {
    case Binding::Kind::Button:
      std::snprintf(buf, sizeof(buf), "b%u", static_cast<unsigned>(binding.index));
      return buf;
    case Binding::Kind::Hat:
      std::snprintf(buf, sizeof(buf), "h%u.%d", static_cast<unsigned>(binding.index),
                    static_cast<int>(binding.value));
      return buf;
    case Binding::Kind::Axis:
      std::snprintf(buf, sizeof(buf), "a%u%c", static_cast<unsigned>(binding.index),
                    binding.value >= 0 ? '+' : '-');
      return buf;
    case Binding::Kind::None:
    default:
      return "none";
  }
}

void AxisTracker::reset() { axes_.fill(Axis{}); }

void AxisTracker::calibrate(int axis, int16_t raw) {
  if (axis < 0 || static_cast<std::size_t>(axis) >= kMaxAxes) return;
  auto& a = axes_[static_cast<std::size_t>(axis)];
  a.active = 0;
  if (raw < -20000) {
    a.mode = Mode::TriggerPos;
    a.rest = raw;
  } else if (raw > 20000) {
    a.mode = Mode::TriggerNeg;
    a.rest = raw;
  } else {
    a.mode = Mode::Centered;
    a.rest = static_cast<int16_t>(std::clamp<int>(raw, -8000, 8000));
  }
}

int8_t AxisTracker::update(int axis, int16_t raw) {
  if (axis < 0 || static_cast<std::size_t>(axis) >= kMaxAxes) return 0;
  auto& a = axes_[static_cast<std::size_t>(axis)];
  constexpr int kPress = 16000;
  constexpr int kRelease = 12000;
  if (a.mode == Mode::TriggerPos) {
    if (a.active == 0) {
      if (raw > 0) a.active = 1;
    } else if (raw < -8000) {
      a.active = 0;
    }
    return a.active;
  }
  if (a.mode == Mode::TriggerNeg) {
    if (a.active == 0) {
      if (raw < 0) a.active = -1;
    } else if (raw > 8000) {
      a.active = 0;
    }
    return a.active;
  }
  const int diff = static_cast<int>(raw) - static_cast<int>(a.rest);
  if (a.active > 0) {
    if (diff < -kPress) a.active = -1;
    else if (diff < kRelease) a.active = 0;
  } else if (a.active < 0) {
    if (diff > kPress) a.active = 1;
    else if (diff > -kRelease) a.active = 0;
  } else {
    if (diff > kPress) a.active = 1;
    else if (diff < -kPress) a.active = -1;
  }
  return a.active;
}

int8_t AxisTracker::state(int axis) const {
  if (axis < 0 || static_cast<std::size_t>(axis) >= kMaxAxes) return 0;
  return axes_[static_cast<std::size_t>(axis)].active;
}

void ButtonMap::clear() {
  bindings_.fill(Binding{});
  custom_ = false;
  logRaw_ = false;
}

Binding ButtonMap::get(Button b) const {
  const auto i = static_cast<std::size_t>(b);
  return i < kButtonCount ? bindings_[i] : Binding{};
}

void ButtonMap::set(Button b, Binding binding, bool deduplicate) {
  const auto i = static_cast<std::size_t>(b);
  if (i >= kButtonCount) return;
  if (deduplicate && binding.valid()) {
    for (auto& existing : bindings_) {
      if (existing == binding) existing = {};
    }
  }
  bindings_[i] = binding;
  refreshActive();
}

int ButtonMap::mappedCount() const {
  int count = 0;
  for (const auto& b : bindings_)
    if (b.valid()) ++count;
  return count;
}

void ButtonMap::refreshActive() { custom_ = mappedCount() > 0; }

bool ButtonMap::parseText(std::string_view text) {
  clear();
  // Strip UTF-8 BOM if present (e.g. saved by Windows Notepad).
  if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
      static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
    text.remove_prefix(3);
  }
  std::size_t pos = 0;
  while (pos <= text.size()) {
    std::size_t end = text.find('\n', pos);
    std::string_view line = end == std::string_view::npos ? text.substr(pos) : text.substr(pos, end - pos);
    pos = end == std::string_view::npos ? text.size() + 1 : end + 1;

    const std::size_t hash = line.find_first_of("#;");
    if (hash != std::string_view::npos) line = line.substr(0, hash);
    line = trim(line);
    if (line.empty()) continue;

    const std::size_t sep = line.find_first_of("=:");
    if (sep == std::string_view::npos) continue;
    const std::string_view key = trim(line.substr(0, sep));
    const std::string_view val = trim(line.substr(sep + 1));

    if (toLower(key) == "log") {
      bool flag = false;
      if (parseBoolFlag(val, flag)) logRaw_ = flag;
      continue;
    }

    Button button = Button::Count;
    Binding binding{};
    if (parseButtonKey(key, button) && parseBinding(val, binding)) {
      bindings_[static_cast<std::size_t>(button)] = binding;
    }
  }
  refreshActive();
  return custom_ || logRaw_;
}

std::string ButtonMap::serialize() const {
  std::ostringstream out;
  out << "# D-TRK handheld button mapping\n"
      << "# Values: b<n> (button), h<hat>.<1|2|4|8> (d-pad hat), a<n>+ / a<n>- (axis), none\n"
      << "# Hat masks: 1=up, 2=right, 4=down, 8=left\n"
      << "# Set log = 1 to print raw controller inputs to launcher.log.\n"
      << "# Delete this file (or use FILE -> SYSTEM -> Buttons... -> Reset) to restore defaults.\n";
  if (logRaw_) out << "log = 1\n";
  for (Button b : kButtonOrder) {
    out << buttonKey(b) << " = " << formatBinding(get(b)) << "\n";
  }
  return out.str();
}

bool ButtonMap::load(const std::filesystem::path& path) {
  clear();
  if (path.empty()) return false;
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::ostringstream buf;
  buf << in.rdbuf();
  if (!in && !in.eof()) return false;
  return parseText(buf.str());
}

bool ButtonMap::save(const std::filesystem::path& path) const {
  if (path.empty()) return false;
  std::error_code ec;
  if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
  if (ec) return false;
  const std::string data = serialize();
  const auto tmp = path.string() + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
  if (std::fclose(f) != 0 || !ok || std::rename(tmp.c_str(), path.c_str()) != 0) {
    std::remove(tmp.c_str());
    return false;
  }
  return true;
}

bool ButtonMap::removeFile(const std::filesystem::path& path) {
  if (path.empty()) return false;
  std::error_code ec;
  const bool removed = std::filesystem::remove(path, ec);
  return !ec && removed;
}

std::filesystem::path ButtonMap::configPath() { return fs::resolve("/settings/controls.cfg"); }

}  // namespace brick
