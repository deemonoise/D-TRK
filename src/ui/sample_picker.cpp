#include "sample_picker.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "app.h"
#include "audio/audio.h"
#include "engine/engine.h"
#include "file_rules.h"
#include "link/bank_client.h"
#include "sample_set.h"
#include "slices.h"
#include "storage/storage.h"

namespace ui {
namespace {

constexpr const char* kRoot = "/samples";
constexpr const char* kImportLabel = "LOAD WAV...";
constexpr const char* kClearLabel = "--- (none)";

void importProgress(uint32_t done, uint32_t total, void* ctx) {
  static_cast<App*>(ctx)->showProgress("IMPORT", done, total);
}

// Reuses an identical (crc + frames) project sample, else builds a unique sanitized name (up to 16 chars).
bool uniqueSampleName(const mt::Project& p, const char* base, uint32_t crc, uint32_t frames,
                      char out[mt::kSampleNameMax + 1], bool& reused) {
  reused = false;
  for (int i = 0; i < p.sampleCount; ++i) {
    if (p.samples[i].crc == crc && p.samples[i].frames == frames) {
      strlcpy(out, p.samples[i].name, mt::kSampleNameMax + 1);
      reused = true;
      return true;
    }
  }
  for (int n = 1; n < 100; ++n) {
    if (n == 1) {
      strlcpy(out, base, mt::kSampleNameMax + 1);
    } else {
      char suf[4];
      snprintf(suf, sizeof(suf), "-%d", n);
      const int keep = mt::kSampleNameMax - static_cast<int>(strlen(suf));
      snprintf(out, mt::kSampleNameMax + 1, "%.*s%s", keep, base, suf);
    }
    if (mt::projSampleFind(p, out) < 0) return p.sampleCount < mt::kProjSamples;
  }
  return false;
}

}  // namespace

bool sampleImportFile(App& app, const char* path, const char* base, char out[mt::kSampleNameMax + 1]) {
  const engine::Status& st = app.status();
  if (st.playing || st.paused) {
    app.toast(audio::bankResultText(audio::BankResult::Busy));
    return false;
  }
  if (!hw::sdReady()) {
    app.toast(audio::bankResultText(audio::BankResult::NoSd));
    return false;
  }
  char nm[mt::kSampleNameMax + 1];
  if (!storage::sanitize(base, nm)) strlcpy(nm, "SMP", sizeof(nm));
  app.showBusy("IMPORT...");
  audio::ImportOut imp{};
  const audio::BankResult r = audio::importToCache(path, imp, nullptr, importProgress, &app);
  if (r != audio::BankResult::Ok) {
    if (r == audio::BankResult::OpenFail || r == audio::BankResult::ReadFail) hw::sdRecover();
    app.toast(audio::bankResultText(r));
    return false;
  }
  mt::Project& p = app.project();
  bool reused = false;
  if (!uniqueSampleName(p, nm, imp.crc, imp.frames, out, reused)) {
    app.toast("SAMPLE LIST FULL");
    return false;
  }
  if (!reused) {
    engine::lockProject();
    const int idx = mt::projSampleSet(p, out, imp.crc, imp.frames);
    engine::unlockProject();
    if (idx < 0) {
      app.toast("SAMPLE LIST FULL");
      return false;
    }
  }
  app.markDirty();
  return true;
}

mt::Instrument& SamplePicker::inst() { return app_.project().instruments[instr_]; }

const char* SamplePicker::currentSample() const {
  const mt::Instrument& m = app_.project().instruments[instr_];
  return lane_ >= 0 && lane_ < mt::kKitLanes ? m.kit[lane_].sample : m.sample;
}

void SamplePicker::open(int instr, int lane) {
  if (open_) close();
  if (!list_.alloc()) return;
  open_ = true;
  instr_ = instr;
  lane_ = lane;
  if (app_.project().sampleCount == 0 && hw::sdReady()) {
    listFiles(cursor_);
  } else {
    const char* cur = currentSample();
    listSamples(cur[0] ? cur : kImportLabel);
  }
}

void SamplePicker::close() {
  if (!open_) return;
  if (files_) list_.cursorName(cursor_, sizeof(cursor_));
  list_.free();
  open_ = false;
  app_.invalidate();
  if (onClose_) onClose_();
}

void SamplePicker::listSamples(const char* select) {
  files_ = false;
  list_.clear();
  list_.setBack(true);
  list_.setPreviewDir(nullptr);
  list_.setNameRight(FileList::kMarkX - 8);
  list_.add(FileList::Kind::Action, kImportLabel, uint8_t(Kind::Import));
  list_.add(FileList::Kind::File, kClearLabel, uint8_t(Kind::Clear));
  const mt::Project& p = app_.project();
  for (int i = 0; i < p.sampleCount; ++i) {
    list_.add(FileList::Kind::File, p.samples[i].name, uint8_t(Kind::Sample), static_cast<int16_t>(i));
  }
  list_.color = [this](int i) {
    const Kind k = static_cast<Kind>(list_.tag(i));
    if (k == Kind::Import) return kCyan;
    if (k == Kind::Clear) return kDim;
    const audio::BankView& v = audio::bankView();
    return (!v.mounted || v.sampleCached(list_.index(i))) ? kText : kRed;
  };
  list_.mark = [this](int i) {
    const Kind k = static_cast<Kind>(list_.tag(i));
    const char* cur = currentSample();
    if (k == Kind::Clear) return cur[0] == 0;
    return k == Kind::Sample && cur[0] != 0 && strcmp(cur, list_.name(i)) == 0;
  };
  list_.finish(select);
  app_.invalidate();
}

void SamplePicker::listFiles(const char* cursor) {
  files_ = true;
  if (strcmp(dir_, kRoot) != 0 && !(hw::sdReady() && hw::sdFs().exists(dir_))) strlcpy(dir_, kRoot, sizeof(dir_));
  list_.clear();
  list_.color = nullptr;
  list_.mark = nullptr;
  list_.setNameRight(FileList::kMarkX - 8);
  static constexpr const char* kWavExts[] = {".wav"};
  list_.addFolder(dir_, kWavExts, 1);
  list_.setBack(strcmp(dir_, kRoot) == 0);
  list_.setPreviewDir(dir_);
  list_.finish(cursor);
  if (list_.count() == 0 && !list_.readFailed() && strcmp(dir_, kRoot) == 0 && hw::sdReady())
    app_.toast("NO /samples/*.wav");
  app_.invalidate();
}

void SamplePicker::applySample(const char* name) {
  mt::Instrument& m = inst();
  if (lane_ >= 0 && lane_ < mt::kKitLanes) {
    if (strcmp(m.kit[lane_].sample, name) == 0) return;
    engine::lockProject();
    strlcpy(m.kit[lane_].sample, name, sizeof(m.kit[lane_].sample));
    engine::unlockProject();
    app_.markDirty();
    return;
  }
  if (strcmp(m.sample, name) == 0) return;
  audio::SampleInfo si{};
  bool haveInfo = false;
  if (name[0]) {
    const int idx = mt::projSampleFind(app_.project(), name);
    if (idx >= 0 && audio::sampleInfo(idx, si) == audio::BankResult::Ok && si.cached) haveInfo = true;
  }
  engine::lockProject();
  mt::sliceClear(m);
  strlcpy(m.sample, name, sizeof(m.sample));
  if (haveInfo) {
    m.root = si.root > 127 ? 127 : si.root;
    m.loop = si.loop < static_cast<uint8_t>(mt::LoopMode::Count) ? si.loop : 0;
  }
  engine::unlockProject();
  app_.markDirty();
}

void SamplePicker::back() {
  if (!files_) {
    close();
    return;
  }
  char left[hw::kNameMax];
  if (!mt::browseUp(dir_, kRoot, left, sizeof(left))) {
    list_.cursorName(cursor_, sizeof(cursor_));
    if (app_.project().sampleCount == 0) {
      close();
      return;
    }
    listSamples(kImportLabel);
    return;
  }
  listFiles(left);
}

void SamplePicker::importFile(int i) {
  char path[sizeof(dir_) + hw::kNameMax];
  const int n = snprintf(path, sizeof(path), "%s/%s", dir_, list_.name(i));
  if (n < 0 || n >= static_cast<int>(sizeof(path))) {
    app_.toast("PATH TOO LONG");
    return;
  }
  char base[hw::kNameMax];
  strlcpy(base, list_.name(i), sizeof(base));
  if (char* dot = strrchr(base, '.')) *dot = 0;
  char nm[mt::kSampleNameMax + 1];
  if (!sampleImportFile(app_, path, base, nm)) return;
  applySample(nm);
  char msg[32];
  snprintf(msg, sizeof(msg), "LOADED %s", nm);
  app_.toast(msg);
  close();
}

void SamplePicker::choose() {
  list_.previewStop();
  const int i = list_.entry();
  if (i < 0 || i >= list_.count()) {
    back();
    return;
  }
  if (files_) {
    if (list_.kind(i) == FileList::Kind::File) {
      importFile(i);
      return;
    }
    switch (mt::browseInto(dir_, sizeof(dir_), kRoot, list_.name(i), FileList::kDepthMax)) {
      case mt::BrowseResult::TooDeep: app_.toast("TOO DEEP"); return;
      case mt::BrowseResult::TooLong: app_.toast("PATH TOO LONG"); return;
      default: listFiles(nullptr); return;
    }
  }
  switch (static_cast<Kind>(list_.tag(i))) {
    case Kind::Import:
      if (!hw::sdReady()) {
        app_.toast(storage::resultText(storage::Result::NoSd));
        return;
      }
      listFiles(cursor_);
      return;
    case Kind::Clear:
      applySample("");
      close();
      return;
    case Kind::Sample:
      applySample(list_.name(i));
      close();
      return;
  }
}

void SamplePicker::act(FileList::Act a) {
  if (a == FileList::Act::Back) {
    list_.previewStop();
    back();
  } else if (a == FileList::Act::Open) {
    choose();
  }
}

void SamplePicker::onInput(const hw::InputEvent& ev) {
  if (!list_.ready()) {
    if (!list_.alloc()) {
      close();
      return;
    }
    listSamples(kImportLabel);
  }
  act(list_.onInput(ev));
}

bool SamplePicker::onPlay() {
  if (!open_) return false;
  return list_.onPlay();
}

void SamplePicker::onTouch(const TouchEvent& ev) {
  if (!list_.ready()) {
    if (!list_.alloc()) {
      close();
      return;
    }
    listSamples(kImportLabel);
  }
  act(list_.onTouch(ev, y0_ + kHeaderH));
}

void SamplePicker::draw(LGFX_Sprite& s, int y0) {
  y0_ = y0;
  if (!list_.ready()) {
    if (!list_.alloc()) {
      close();
      return;
    }
    listSamples(kImportLabel);
  }
  if (files_) {
    char title[24];
    if (lane_ >= 0) snprintf(title, sizeof(title), "L%d LOAD WAV", lane_ + 1);
    else snprintf(title, sizeof(title), "I%02d LOAD WAV", instr_ + 1);
    FileList::drawHeader(s, y0, title, dir_);
  } else {
    char title[24];
    if (lane_ >= 0) snprintf(title, sizeof(title), "L%d SAMPLE", lane_ + 1);
    else snprintf(title, sizeof(title), "I%02d SAMPLE", instr_ + 1);
    FileList::drawHeader(s, y0, title, nullptr);
  }
  list_.draw(s, y0 + kHeaderH);
}

}  // namespace ui
