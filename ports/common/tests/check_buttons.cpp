#include "button_map.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
using brick::AxisTracker;
using brick::Binding;
using brick::Button;
using brick::ButtonMap;

void require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

void testBindings() {
  Binding b{};
  require(brick::parseBinding("b0", b) && b == Binding{Binding::Kind::Button, 0, 0}, "parse b0");
  require(brick::formatBinding(b) == "b0", "format b0");
  require(brick::parseBinding("  B15 ", b) && b == Binding{Binding::Kind::Button, 15, 0}, "parse B15");
  require(brick::parseBinding("h0.1", b) && b == Binding{Binding::Kind::Hat, 0, 1}, "parse h0.1");
  require(brick::parseBinding("H2.left", b) && b == Binding{Binding::Kind::Hat, 2, 8}, "parse H2.left");
  require(brick::formatBinding(b) == "h2.8", "format h2.8");
  require(brick::parseBinding("a3+", b) && b == Binding{Binding::Kind::Axis, 3, 1}, "parse a3+");
  require(brick::parseBinding("-a4", b) && b == Binding{Binding::Kind::Axis, 4, -1}, "parse -a4");
  require(brick::formatBinding(b) == "a4-", "format a4-");
  require(brick::parseBinding("none", b) && !b.valid(), "parse none");
  require(brick::parseBinding("-", b) && !b.valid(), "parse dash");
  require(brick::formatBinding(b) == "none", "format none");

  require(!brick::parseBinding("b256", b), "reject button overflow");
  require(!brick::parseBinding("b-1", b), "reject negative button");
  require(!brick::parseBinding("h0.3", b), "reject diagonal hat mask");
  require(!brick::parseBinding("h0.0", b), "reject zero hat mask");
  require(!brick::parseBinding("a1", b), "reject axis without sign");
  require(!brick::parseBinding("garbage", b), "reject unknown token");

  Button key = Button::Count;
  require(brick::parseButtonKey("dpup", key) && key == Button::Up, "alias dpup");
  require(brick::parseButtonKey("BACK", key) && key == Button::Select, "alias BACK");
  require(brick::parseButtonKey("LT", key) && key == Button::L2, "alias LT");
  require(!brick::parseButtonKey("unknown", key), "reject unknown key");
}

void testConfigParseAndRoundtrip() {
  ButtonMap map;
  // UTF-8 BOM, CRLF, comments, aliases, and log flag.
  const std::string cfg =
      "\xEF\xBB\xBF# R36S clone example\r\n"
      "log = 1 ; print raw events\r\n"
      "up = b8\r\n"
      "down : b9\r\n"
      "left = h0.8 # inline comment\r\n"
      "right = h0.right\r\n"
      "a = b0\r\n"
      "b = b1\r\n"
      "l2 = +a2\r\n"
      "r2 = a5+\r\n"
      "select = b12\r\n"
      "start = b13\r\n"
      "invalid_key = b99\r\n"
      "x = not_a_binding\r\n";

  require(map.parseText(cfg), "parse valid config");
  require(map.active(), "config is active");
  require(map.logRaw(), "log flag parsed");
  require(map.mappedCount() == 10, "10 valid bindings loaded");
  require(map.get(Button::Up) == Binding{Binding::Kind::Button, 8, 0}, "up=b8");
  require(map.get(Button::Down) == Binding{Binding::Kind::Button, 9, 0}, "down=b9");
  require(map.get(Button::Left) == Binding{Binding::Kind::Hat, 0, 8}, "left=h0.8");
  require(map.get(Button::Right) == Binding{Binding::Kind::Hat, 0, 2}, "right=h0.2");
  require(map.get(Button::L2) == Binding{Binding::Kind::Axis, 2, 1}, "l2=a2+");
  require(!map.get(Button::X).valid(), "invalid binding left unset");

  // Comment-only config does not activate custom mode.
  ButtonMap empty;
  require(!empty.parseText("# only comments\n  \n"), "comment-only returns false");
  require(!empty.active() && !empty.logRaw(), "comment-only stays inactive");

  // Log-only config enables raw logging without overriding built-in defaults.
  ButtonMap logOnly;
  require(logOnly.parseText("log = 1\n"), "log-only returns true");
  require(!logOnly.active() && logOnly.logRaw(), "log-only leaves defaults active");

  // Deduplication in wizard mode.
  map.set(Button::Y, Binding{Binding::Kind::Button, 0, 0}, true);
  require(map.get(Button::Y) == Binding{Binding::Kind::Button, 0, 0}, "Y bound to b0");
  require(!map.get(Button::A).valid(), "previous A=b0 deduplicated");

  // forEachMatch.
  std::vector<Button> matched;
  map.forEachMatch(Binding{Binding::Kind::Button, 13, 0}, [&](Button b) { matched.push_back(b); });
  require(matched.size() == 1 && matched[0] == Button::Start, "forEachMatch finds Start");

  // Disk save -> load -> removeFile roundtrip.
  auto pattern = (std::filesystem::temp_directory_path() / "d-trk-btn-XXXXXX").string();
  require(mkdtemp(pattern.data()) != nullptr, "create temp dir");
  const auto dir = std::filesystem::path(pattern);
  const auto file = dir / "settings" / "controls.cfg";
  require(map.save(file), "save controls.cfg");
  ButtonMap reloaded;
  require(reloaded.load(file), "reload controls.cfg");
  require(reloaded.active() && reloaded.logRaw(), "reloaded flags match");
  require(reloaded.mappedCount() == map.mappedCount(), "reloaded count matches");
  for (Button b : brick::kButtonOrder) {
    require(reloaded.get(b) == map.get(b), "reloaded binding matches");
  }
  require(ButtonMap::removeFile(file), "remove controls.cfg");
  require(!std::filesystem::exists(file), "controls.cfg removed");
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}

void testAxisTracker() {
  AxisTracker tracker;
  tracker.reset();

  // Centered stick with slight positive drift.
  tracker.calibrate(0, 2000);
  require(tracker.update(0, 10000) == 0, "within deadzone");
  require(tracker.update(0, 19000) == 1, "positive press");
  require(tracker.update(0, 15000) == 1, "positive hysteresis holds");
  require(tracker.update(0, 13000) == 0, "positive release");
  require(tracker.update(0, -15000) == -1, "negative press");
  require(tracker.update(0, 20000) == 1, "direct -1 to +1 flip");
  require(tracker.update(0, 2000) == 0, "back to center");

  // Analog trigger resting at -32768.
  tracker.calibrate(2, -32768);
  require(tracker.update(2, -32768) == 0, "trigger rest stays 0");
  require(tracker.update(2, -1000) == 0, "trigger partial pull stays 0");
  require(tracker.update(2, 1000) == 1, "trigger press activates +1");
  require(tracker.update(2, -5000) == 1, "trigger hysteresis holds");
  require(tracker.update(2, -10000) == 0, "trigger release");

  // Inverted analog trigger resting at +32767.
  tracker.calibrate(3, 32767);
  require(tracker.update(3, 32767) == 0, "inverted trigger rest stays 0");
  require(tracker.update(3, -1000) == -1, "inverted trigger press activates -1");
  require(tracker.update(3, 10000) == 0, "inverted trigger release");
}

}  // namespace

int main() {
  try {
    testBindings();
    testConfigParseAndRoundtrip();
    testAxisTracker();
    std::puts("Button mapping parser, controls.cfg roundtrip and axis tracker OK");
    return 0;
  } catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
}
