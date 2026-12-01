#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace brick {

enum class Button { Down, Up, Left, Right, B, A, Y, X, L1, R1, L2, R2, Select, Start, Count };

constexpr std::size_t kButtonCount = static_cast<std::size_t>(Button::Count);

// Order used in the remap wizard and when writing controls.cfg.
inline constexpr std::array<Button, kButtonCount> kButtonOrder = {
    Button::Up, Button::Down, Button::Left, Button::Right,
    Button::A,  Button::B,    Button::X,    Button::Y,
    Button::L1, Button::R1,   Button::L2,   Button::R2,
    Button::Select, Button::Start,
};

struct Binding {
  enum class Kind : uint8_t { None, Button, Hat, Axis };

  Kind kind = Kind::None;
  uint8_t index = 0;
  // Hat: SDL_HAT_UP(1) / RIGHT(2) / DOWN(4) / LEFT(8). Axis: +1 or -1.
  int8_t value = 0;

  bool valid() const { return kind != Kind::None; }
  bool operator==(const Binding& other) const {
    return kind == other.kind && index == other.index && value == other.value;
  }
  bool operator!=(const Binding& other) const { return !(*this == other); }
};

const char* buttonKey(Button b);
const char* buttonLabel(Button b);
const char* buttonShortLabel(Button b);
bool parseButtonKey(std::string_view text, Button& out);

bool parseBinding(std::string_view text, Binding& out);
std::string formatBinding(Binding binding);

class AxisTracker {
 public:
  static constexpr std::size_t kMaxAxes = 32;

  void reset();
  void calibrate(int axis, int16_t raw);
  int8_t update(int axis, int16_t raw);
  int8_t state(int axis) const;

 private:
  enum class Mode : uint8_t { Centered, TriggerPos, TriggerNeg };

  struct Axis {
    Mode mode = Mode::Centered;
    int16_t rest = 0;
    int8_t active = 0;
  };
  std::array<Axis, kMaxAxes> axes_{};
};

class ButtonMap {
 public:
  void clear();
  bool active() const { return custom_; }
  bool logRaw() const { return logRaw_; }
  void setLogRaw(bool on) { logRaw_ = on; }

  Binding get(Button b) const;
  void set(Button b, Binding binding, bool deduplicate = false);
  int mappedCount() const;

  bool parseText(std::string_view text);
  std::string serialize() const;

  bool load(const std::filesystem::path& path);
  bool save(const std::filesystem::path& path) const;
  static bool removeFile(const std::filesystem::path& path);
  static std::filesystem::path configPath();

  template <typename Fn>
  void forEachMatch(Binding binding, Fn&& fn) const {
    if (!binding.valid()) return;
    for (std::size_t i = 0; i < kButtonCount; ++i) {
      if (bindings_[i] == binding) fn(static_cast<Button>(i));
    }
  }

 private:
  void refreshActive();
  std::array<Binding, kButtonCount> bindings_{};
  bool custom_ = false;
  bool logRaw_ = false;
};

}  // namespace brick
