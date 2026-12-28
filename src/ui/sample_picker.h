#pragma once
#include <functional>
#include "file_list.h"
#include "hw/input.h"
#include "hw/lgfx_config.h"
#include "hw/sdcard.h"
#include "model.h"
#include "theme.h"
#include "touch.h"

namespace ui {

class App;

// Imports a WAV sample at path into the bank and the project's sample list under a sanitized name
// made from base (cut to 16 chars; reuses an existing entry with the same crc+frames, or appends
// "-2", "-3"... when another sample holds that name). out = the name used.
// Toasts and returns false on failure (also while the transport runs: STOP PLAYBACK FIRST).
bool sampleImportFile(App& app, const char* path, const char* base, char out[mt::kSampleNameMax + 1]);

// Direct sample picker / WAV loader over the work area (INST SMPL page & KIT lane Sample rows).
// When the project already has samples, opens on the project list with "LOAD WAV..." at the top
// (cursor on the current sample, or on "LOAD WAV..." when empty). When the project has no samples
// yet, jumps straight into /samples on the SD card so a WAV can be previewed (Play / first tap)
// and loaded in one click without visiting FILE or typing a name.
// The /samples subfolder and cursor are kept across openings for fast multi-lane KIT building.
class SamplePicker {
 public:
  explicit SamplePicker(App& app) : app_(app) {}
  void setOnClose(std::function<void()> f) { onClose_ = std::move(f); }
  // lane < 0: SAMPLE instrument; lane >= 0: KIT lane 0..15.
  void open(int instr, int lane = -1);
  void close();
  bool isOpen() const { return open_; }
  void onInput(const hw::InputEvent& ev);
  void onTouch(const TouchEvent& ev);
  bool onPlay();  // /samples browser: previews the selected WAV
  void draw(LGFX_Sprite& s, int y0);

 private:
  static constexpr int kMaxEntries = 512;
  static constexpr int kHeaderH = FileList::kHeaderH;
  enum class Kind : uint8_t { Sample, Import, Clear };

  mt::Instrument& inst();
  const char* currentSample() const;
  void listSamples(const char* select);
  void listFiles(const char* cursor);
  void act(FileList::Act a);
  void choose();
  void back();
  void importFile(int i);
  void applySample(const char* name);

  App& app_;
  std::function<void()> onClose_;
  bool open_ = false;
  bool files_ = false;  // browsing /samples on SD
  int instr_ = 0;
  int lane_ = -1;  // -1 = SAMPLE instrument, 0..15 = KIT lane
  FileList list_{app_, kMaxEntries};
  int y0_ = kAreaY;
  char dir_[128] = "/samples";       // kept while powered
  char cursor_[hw::kNameMax] = {0};  // /samples cursor when left
};

}  // namespace ui
