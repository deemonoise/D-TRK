#include "deck_panel.h"
#include "automation.h"
#include "brick_runtime.h"
#include "engine/engine.h"
#include "hd_font.h"
#include "hw/lgfx_config.h"
#include "note_name.h"
#include "perf_fx.h"
#include "scale.h"
#include "scene.h"
#include "ui/app.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace brick {
namespace {

#ifdef __SWITCH__
// Nintendo Switch 16:9 (1280x720) Studio Deck layout.
constexpr int kMainW = 900;
constexpr int kMainH = 600;
constexpr int kDeckW = LGFX::deckWidth;
constexpr int kDeckH = LGFX::deckHeight;

// Fullscreen return pill in the right 100px letterbox strip (x: 1180..1280).
constexpr SDL_Rect kDeckReturnRect{1206, 270, 66, 180};

// Right column layout (x: 900..1280, y: 0..720).
constexpr int kRightX = 900;
constexpr int kBtnCol0 = 910, kBtnCol1 = 1094;
constexpr int kBtnW = 176, kBtnH = 48, kBtnGapY = 6, kBtnTopY = 8;

constexpr SDL_Rect kBtnPlay{kBtnCol0, kBtnTopY, kBtnW, kBtnH};
constexpr SDL_Rect kBtnRec{kBtnCol1, kBtnTopY, kBtnW, kBtnH};
constexpr SDL_Rect kBtnFill{kBtnCol0, kBtnTopY + (kBtnH + kBtnGapY), kBtnW, kBtnH};
constexpr SDL_Rect kBtnUndo{kBtnCol1, kBtnTopY + (kBtnH + kBtnGapY), kBtnW, kBtnH};
constexpr SDL_Rect kBtnLatch{kBtnCol0, kBtnTopY + 2 * (kBtnH + kBtnGapY), kBtnW, kBtnH};
constexpr SDL_Rect kBtnFull{kBtnCol1, kBtnTopY + 2 * (kBtnH + kBtnGapY), kBtnW, kBtnH};

// Scene crossfader block (y: 172..262).
constexpr SDL_Rect kSceneABtn{910, 172, 76, 32};
constexpr SDL_Rect kSceneBBtn{1194, 172, 76, 32};
constexpr SDL_Rect kXfadeTrack{910, 210, 360, 52};
constexpr int kXfadeInnerX0 = 924, kXfadeInnerX1 = 1256;

// Lower right module (y: 270..712).
constexpr SDL_Rect kTabXy{910, 270, 176, 34};
constexpr SDL_Rect kTabKnobs{1094, 270, 176, 34};
constexpr SDL_Rect kModBox{910, 310, 360, 402};

// Knob fader geometry inside kModBox.
constexpr int kKnobCount = 4;
constexpr int kKnobX0 = 923, kKnobPitch = 86, kKnobW = 76;
constexpr int kKnobTrackY = 352, kKnobTrackH = 298;

// Bottom bar layout (x: 0..900, y: 600..720).
constexpr int kBotY = kMainH;
constexpr SDL_Rect kModePerf{8, kBotY + 4, 92, 28};
constexpr SDL_Rect kModeMute{106, kBotY + 4, 92, 28};
constexpr SDL_Rect kModePads{204, kBotY + 4, 92, 28};

constexpr int kBotStatusX = 308, kBotStatusY = kBotY + 9;
constexpr SDL_Rect kCtxRight0{684, kBotY + 4, 100, 28};
constexpr SDL_Rect kCtxRight1{792, kBotY + 4, 100, 28};

constexpr int kPadX0 = 8, kPadPitch = 111, kPadW = 105, kPadY = kBotY + 36, kPadH = 78;
#else
constexpr int kMainW = 960;
constexpr int kMainH = 640;
constexpr int kDeckW = LGFX::deckWidth;
constexpr int kDeckH = LGFX::deckHeight;

// Fullscreen return pill in the right 40px letterbox bar (x: 1240..1280).
constexpr SDL_Rect kDeckReturnRect{1242, 310, 36, 180};

// Right column layout (x: 960..1280, y: 0..800).
constexpr int kRightX = 960;
constexpr int kBtnCol0 = 970, kBtnCol1 = 1124;
constexpr int kBtnW = 146, kBtnH = 58, kBtnGapY = 8, kBtnTopY = 10;

constexpr SDL_Rect kBtnPlay{kBtnCol0, kBtnTopY, kBtnW, kBtnH};
constexpr SDL_Rect kBtnRec{kBtnCol1, kBtnTopY, kBtnW, kBtnH};
constexpr SDL_Rect kBtnFill{kBtnCol0, kBtnTopY + (kBtnH + kBtnGapY), kBtnW, kBtnH};
constexpr SDL_Rect kBtnUndo{kBtnCol1, kBtnTopY + (kBtnH + kBtnGapY), kBtnW, kBtnH};
constexpr SDL_Rect kBtnLatch{kBtnCol0, kBtnTopY + 2 * (kBtnH + kBtnGapY), kBtnW, kBtnH};
constexpr SDL_Rect kBtnFull{kBtnCol1, kBtnTopY + 2 * (kBtnH + kBtnGapY), kBtnW, kBtnH};

// Scene crossfader block (y: 214..332).
constexpr SDL_Rect kSceneABtn{970, 218, 72, 34};
constexpr SDL_Rect kSceneBBtn{1198, 218, 72, 34};
constexpr SDL_Rect kXfadeTrack{970, 260, 300, 62};
constexpr int kXfadeInnerX0 = 984, kXfadeInnerX1 = 1256;

// Lower right module (y: 336..790).
constexpr SDL_Rect kTabXy{970, 338, 146, 38};
constexpr SDL_Rect kTabKnobs{1124, 338, 146, 38};
constexpr SDL_Rect kModBox{970, 384, 300, 406};

// Knob fader geometry inside kModBox.
constexpr int kKnobCount = 4;
constexpr int kKnobX0 = 980, kKnobPitch = 72, kKnobW = 64;
constexpr int kKnobTrackY = 432, kKnobTrackH = 296;

// Bottom bar layout (x: 0..960, y: 640..800).
constexpr int kBotY = kMainH;
constexpr SDL_Rect kModePerf{8, kBotY + 6, 98, 34};
constexpr SDL_Rect kModeMute{114, kBotY + 6, 98, 34};
constexpr SDL_Rect kModePads{220, kBotY + 6, 98, 34};

constexpr int kBotStatusX = 336, kBotStatusY = kBotY + 13;
constexpr SDL_Rect kCtxRight0{740, kBotY + 6, 102, 34};
constexpr SDL_Rect kCtxRight1{850, kBotY + 6, 102, 34};

constexpr int kPadX0 = 8, kPadPitch = 119, kPadW = 111, kPadY = kBotY + 46, kPadH = 106;
#endif

bool hit(const SDL_Rect& r, int x, int y) {
  return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

void setColor565(SDL_Renderer* r, uint16_t c, uint8_t alpha = 255) {
  const uint8_t red = static_cast<uint8_t>(((c >> 11) & 0x1F) * 255 / 31);
  const uint8_t green = static_cast<uint8_t>(((c >> 5) & 0x3F) * 255 / 63);
  const uint8_t blue = static_cast<uint8_t>((c & 0x1F) * 255 / 31);
  SDL_SetRenderDrawColor(r, red, green, blue, alpha);
}

void rgb565To888(uint16_t c, uint8_t& red, uint8_t& green, uint8_t& blue) {
  red = static_cast<uint8_t>(((c >> 11) & 0x1F) * 255 / 31);
  green = static_cast<uint8_t>(((c >> 5) & 0x3F) * 255 / 63);
  blue = static_cast<uint8_t>((c & 0x1F) * 255 / 31);
}

void fillRect(SDL_Renderer* r, const SDL_Rect& rect, uint16_t color) {
  setColor565(r, color);
  SDL_RenderFillRect(r, &rect);
}

void fillRoundedRect(SDL_Renderer* r, const SDL_Rect& rect, int rad, uint16_t color, uint8_t alpha = 255) {
  if (rect.w <= 0 || rect.h <= 0) return;
  rad = std::clamp(rad, 0, std::min(rect.w, rect.h) / 2);
  SDL_SetRenderDrawBlendMode(r, alpha < 255 ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
  setColor565(r, color, alpha);
  if (rad <= 0) {
    SDL_RenderFillRect(r, &rect);
    return;
  }
  // Center horizontal band
  SDL_Rect mid{rect.x, rect.y + rad, rect.w, rect.h - 2 * rad};
  if (mid.h > 0) SDL_RenderFillRect(r, &mid);
  // Top and bottom rounded caps with smooth anti-aliased edge pixels
  SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
  const float fr = static_cast<float>(rad);
  for (int dy = 0; dy < rad; ++dy) {
    const float yDist = fr - static_cast<float>(dy) - 0.5f;
    const float xSpan = std::sqrt(std::max(0.f, fr * fr - yDist * yDist));
    const int inset = static_cast<int>(std::floor(fr - xSpan));
    const float edgeFrac = std::clamp(xSpan - (fr - static_cast<float>(inset + 1)), 0.f, 1.f);
    const int x0 = rect.x + inset + 1;
    const int w0 = rect.w - 2 * (inset + 1);
    const int yTop = rect.y + dy;
    const int yBot = rect.y + rect.h - 1 - dy;
    setColor565(r, color, alpha);
    if (w0 > 0) {
      SDL_RenderDrawLine(r, x0, yTop, x0 + w0 - 1, yTop);
      SDL_RenderDrawLine(r, x0, yBot, x0 + w0 - 1, yBot);
    }
    const uint8_t ea = static_cast<uint8_t>(std::lround(edgeFrac * static_cast<float>(alpha)));
    if (ea > 0) {
      setColor565(r, color, ea);
      SDL_RenderDrawPoint(r, rect.x + inset, yTop);
      SDL_RenderDrawPoint(r, rect.x + rect.w - 1 - inset, yTop);
      SDL_RenderDrawPoint(r, rect.x + inset, yBot);
      SDL_RenderDrawPoint(r, rect.x + rect.w - 1 - inset, yBot);
    }
  }
}

void drawRoundedBorder(SDL_Renderer* r, const SDL_Rect& rect, int rad, uint16_t color, int thickness = 1) {
  if (rect.w <= 2 || rect.h <= 2) return;
  rad = std::clamp(rad, 0, std::min(rect.w, rect.h) / 2);
  SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
  for (int t = 0; t < thickness; ++t) {
    const int x = rect.x + t, y = rect.y + t;
    const int w = rect.w - 2 * t, h = rect.h - 2 * t;
    const int rr = std::max(0, rad - t);
    if (w <= 0 || h <= 0) break;
    setColor565(r, color, 255);
    // Straight edges
    SDL_RenderDrawLine(r, x + rr, y, x + w - 1 - rr, y);
    SDL_RenderDrawLine(r, x + rr, y + h - 1, x + w - 1 - rr, y + h - 1);
    SDL_RenderDrawLine(r, x, y + rr, x, y + h - 1 - rr);
    SDL_RenderDrawLine(r, x + w - 1, y + rr, x + w - 1, y + h - 1 - rr);
    // Smooth corner arcs
    if (rr > 0) {
      const float fr = static_cast<float>(rr);
      for (int dy = 0; dy <= rr; ++dy) {
        for (int dx = 0; dx <= rr; ++dx) {
          const float dist = std::sqrt(static_cast<float>(dx * dx + dy * dy));
          const float diff = std::fabs(dist - fr);
          if (diff < 1.f) {
            const uint8_t a = static_cast<uint8_t>(std::lround((1.f - diff) * 255.f));
            setColor565(r, color, a);
            SDL_RenderDrawPoint(r, x + rr - dx, y + rr - dy);
            SDL_RenderDrawPoint(r, x + w - 1 - rr + dx, y + rr - dy);
            SDL_RenderDrawPoint(r, x + rr - dx, y + h - 1 - rr + dy);
            SDL_RenderDrawPoint(r, x + w - 1 - rr + dx, y + h - 1 - rr + dy);
          }
        }
      }
    }
  }
}

void fillCircleAA(SDL_Renderer* r, int cx, int cy, int rad, uint16_t color, uint8_t alpha = 255) {
  SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
  const float fr = static_cast<float>(rad);
  for (int dy = -rad - 1; dy <= rad + 1; ++dy) {
    for (int dx = -rad - 1; dx <= rad + 1; ++dx) {
      const float dist = std::sqrt(static_cast<float>(dx * dx + dy * dy));
      const float cov = std::clamp(fr + 0.5f - dist, 0.f, 1.f);
      if (cov > 0.f) {
        setColor565(r, color, static_cast<uint8_t>(std::lround(cov * static_cast<float>(alpha))));
        SDL_RenderDrawPoint(r, cx + dx, cy + dy);
      }
    }
  }
}

template <int W, int H, int Stride>
SDL_Texture* buildFontAtlas(SDL_Renderer* r, const uint8_t (&glyphs)[95][H * Stride]) {
  // 1px transparent padding around every glyph prevents linear-filter bleed across neighbors at
  // non-integer desktop scales (e.g. 1920x1080 fullscreen = 1.35x).
  constexpr int kCellW = W + 2;
  constexpr int kCellH = H + 2;
  const int atlasW = 95 * kCellW;
  std::vector<uint32_t> pixels(static_cast<size_t>(atlasW * kCellH), 0);
  for (int g = 0; g < 95; ++g) {
    for (int row = 0; row < H; ++row) {
      const uint8_t* srcRow = glyphs[g] + row * Stride;
      uint32_t* dstRow = pixels.data() + (row + 1) * atlasW + g * kCellW + 1;
      for (int col = 0; col < W; ++col) {
        const uint8_t pair = srcRow[col >> 1];
        const uint8_t a4 = (col & 1) ? (pair & 0x0F) : (pair >> 4);
        const uint32_t a8 = static_cast<uint32_t>(a4 * 17);
        dstRow[col] = (a8 << 24) | 0x00FFFFFFu;
      }
    }
  }
  SDL_Texture* tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, atlasW, kCellH);
  if (!tex) return nullptr;
  SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
  SDL_SetTextureScaleMode(tex, SDL_ScaleModeLinear);
  SDL_UpdateTexture(tex, nullptr, pixels.data(), atlasW * static_cast<int>(sizeof(uint32_t)));
  return tex;
}

}  // namespace

DeckPanel::DeckPanel(ui::App& app, LGFX& display) : app_(app), display_(display) {}

DeckPanel::~DeckPanel() {
  releaseAll();
  if (boldTex_) SDL_DestroyTexture(boldTex_);
  if (smallTex_) SDL_DestroyTexture(smallTex_);
}

void DeckPanel::ensureFonts(SDL_Renderer* r) const {
  if (!r) return;
  if (!boldTex_) boldTex_ = buildFontAtlas<kHdBoldW, kHdBoldH, kHdBoldStride>(r, kHdBold);
  if (!smallTex_) smallTex_ = buildFontAtlas<kHdSmallW, kHdSmallH, kHdSmallStride>(r, kHdSmall);
}

void DeckPanel::drawTextHd(SDL_Renderer* r, const char* text, int x, int y, bool bold, uint16_t color) const {
  if (!text || !*text) return;
  SDL_Texture* tex = bold ? boldTex_ : smallTex_;
  if (!tex) return;
  uint8_t cr = 255, cg = 255, cb = 255;
  rgb565To888(color, cr, cg, cb);
  SDL_SetTextureColorMod(tex, cr, cg, cb);
  const int cw = bold ? kHdBoldW : kHdSmallW;
  const int ch = bold ? kHdBoldH : kHdSmallH;
  // Slightly tighter advance looks cleaner for smooth proportional feel while staying monospace.
  const int adv = bold ? 14 : 9;
  for (; *text; ++text, x += adv) {
    const unsigned char c = static_cast<unsigned char>(*text);
    if (c == ' ') continue;
    const int idx = (c >= 32 && c <= 126) ? c - 32 : '?' - 32;
    SDL_Rect src{idx * (cw + 2) + 1, 1, cw, ch};
    SDL_Rect dst{x, y, cw, ch};
    SDL_RenderCopy(r, tex, &src, &dst);
  }
}

void DeckPanel::drawCenteredHd(SDL_Renderer* r, const char* text, const SDL_Rect& box, bool bold, uint16_t color,
                               int yOffset) const {
  if (!text || !*text) return;
  const int len = static_cast<int>(std::strlen(text));
  const int cw = bold ? kHdBoldW : kHdSmallW;
  const int ch = bold ? kHdBoldH : kHdSmallH;
  const int adv = bold ? 14 : 9;
  const int tw = len > 0 ? (len - 1) * adv + cw : 0;
  const int x = box.x + (box.w - tw) / 2;
  const int y = box.y + (box.h - ch) / 2 + yOffset;
  drawTextHd(r, text, x, y, bold, color);
}

DeckPanel::PointerSlot* DeckPanel::findSlot(int64_t id) {
  for (auto& s : slots_)
    if (s.active && s.id == id) return &s;
  return nullptr;
}

DeckPanel::PointerSlot* DeckPanel::allocSlot(int64_t id) {
  if (auto* existing = findSlot(id)) return existing;
  for (auto& s : slots_) {
    if (!s.active) {
      s = {};
      s.active = true;
      s.id = id;
      return &s;
    }
  }
  return nullptr;
}

void DeckPanel::releaseSlot(PointerSlot& slot) {
  if (!slot.active) return;
  switch (slot.target) {
    case Target::PerfPad:
      if (slot.index >= 0 && !(perfLatchMask_ & (1u << slot.index))) {
        app_.perf().padRelease(slot.index);
      }
      break;
    case Target::NotePad:
      if (slot.note >= 0) app_.deckNoteOff(slot.note);
      break;
    case Target::Fill:
      app_.deckFill(false);
      break;
    case Target::XyPad:
      if (!xyLatched_ && !rStickXyActive_) {
        app_.perf().deckXyUp();
        xyX_ = kModBox.w / 2;
        xyY_ = kModBox.h / 2;
      }
      break;
    case Target::Knob: {
      const int k = slot.index;
      slot = {};
      if (k >= 0 && !liveKnobRecLatched_ && !hasPointerKnob(k) &&
          !(rStickKnobMoving_ && selectedKnob_ == k)) {
        clearLiveKnob(k);
      }
      app_.invalidate();
      return;
    }
    default:
      break;
  }
  slot = {};
  app_.invalidate();
}

void DeckPanel::releaseAll() {
  for (auto& s : slots_) releaseSlot(s);
  if (rStickXyActive_) {
    rStickXyActive_ = false;
    if (!xyLatched_) app_.perf().deckXyUp();
  }
  rStickX_ = 0.f;
  rStickY_ = 0.f;
  rStickKnobDir_ = 0;
  rStickKnobAccum_ = 0.f;
  rStickKnobMoving_ = false;
  clearLiveKnob(-1);
  releaseLatched();
}

void DeckPanel::releaseLatched() {
  bool changed = false;
  if (perfLatchMask_ != 0) {
    for (int i = 0; i < mt::kPerfButtons; ++i) {
      if (perfLatchMask_ & (1u << i)) app_.perf().padRelease(i);
    }
    perfLatchMask_ = 0;
    changed = true;
  }
  if (xyLatched_) {
    xyLatched_ = false;
    app_.perf().deckXyUp();
    if (!hasPointerXy()) {
      xyX_ = kModBox.w / 2;
      xyY_ = kModBox.h / 2;
    }
    changed = true;
  }
  if (changed) app_.invalidate();
}

bool DeckPanel::hasPointerXy() const {
  for (const auto& s : slots_)
    if (s.active && s.target == Target::XyPad) return true;
  return false;
}

bool DeckPanel::hasPointerKnob(int knobIdx) const {
  for (const auto& s : slots_)
    if (s.active && s.target == Target::Knob && s.index == knobIdx) return true;
  return false;
}

void DeckPanel::clearLiveKnob(int knobIdx) {
  if (liveKnobMask_ == 0 || liveKnobTrack_ < 0) {
    liveKnobMask_ = 0;
    liveKnobTrack_ = -1;
    liveKnobRecLatched_ = false;
    return;
  }
  const uint8_t tr = static_cast<uint8_t>(liveKnobTrack_);
  if (knobIdx < 0) {
    brick::clearLiveLock(tr, -1);
    liveKnobMask_ = 0;
    liveKnobTrack_ = -1;
    liveKnobRecLatched_ = false;
    return;
  }
  if (knobIdx >= kKnobCount || !(liveKnobMask_ & (1u << knobIdx))) return;
  const mt::Project& p = app_.project();
  const mt::Instrument& inst = p.instruments[p.tracks[tr].instr % mt::kInstruments];
  int lockIdx = -1;
  if (knobIdx == 0) lockIdx = mt::kLockFlt;
  else if (knobIdx == 1) lockIdx = mt::kLockRes;
  else if (knobIdx == 2 && (inst.type == mt::InstrType::Fm || inst.type == mt::InstrType::Drum))
    lockIdx = mt::kMacDec;
  else if (knobIdx == 3) lockIdx = mt::kLockDly;
  if (lockIdx >= 0) brick::clearLiveLock(tr, lockIdx);
  liveKnobMask_ &= static_cast<uint8_t>(~(1u << knobIdx));
  if (liveKnobMask_ == 0) {
    liveKnobTrack_ = -1;
    liveKnobRecLatched_ = false;
  }
}

void DeckPanel::sync() {
  const uint32_t now = SDL_GetTicks();
  const uint32_t dtMs = (lastSyncMs_ != 0) ? std::min<uint32_t>(now - lastSyncMs_, 50u) : 0u;
  lastSyncMs_ = now;
  const auto& st = app_.status();
  if (liveKnobMask_ != 0) {
    const bool trackChanged = liveKnobTrack_ != app_.curTrack();
    const bool stopped = !st.playing;
    const bool recEnded = liveKnobRecLatched_ && (!app_.deckRecording() || st.loop != liveKnobRecLoop_);
    if (trackChanged || stopped) {
      clearLiveKnob(-1);
    } else if (recEnded) {
      liveKnobRecLatched_ = false;
      for (int k = 0; k < kKnobCount; ++k) {
        if ((liveKnobMask_ & (1u << k)) && !hasPointerKnob(k) &&
            !(rStickKnobMoving_ && selectedKnob_ == k)) {
          clearLiveKnob(k);
        }
      }
      app_.invalidate();
    }
  }
  if (app_.perf().heldCount() == 0) {
    if (perfLatchMask_ != 0 || xyLatched_) {
      const bool wasXy = xyLatched_;
      perfLatchMask_ = 0;
      xyLatched_ = false;
      if (wasXy && !hasPointerXy() && !rStickXyActive_) {
        xyX_ = kModBox.w / 2;
        xyY_ = kModBox.h / 2;
      }
      app_.invalidate();
    }
  }
  // Smooth continuous knob adjustment when right stick is deflected vertically in KNOBS mode.
  if (rightMode_ == RightMode::Knobs && display_.deckCanvas() && display_.deckPanels() && dtMs > 0) {
    const float ay = std::fabs(rStickY_);
    constexpr float kDead = 0.22f;
    if (ay > kDead) {
      knobStickActive_ = true;
      rStickKnobMoving_ = true;
      const float norm = std::clamp((ay - kDead) / (1.f - kDead), 0.f, 1.f);
      // Up (rStickY_ < 0) increases value; non-linear curve gives 1-step precision near deadzone.
      const float rate = 15.f + 135.f * norm * std::sqrt(norm);
      const float dir = (rStickY_ < 0.f) ? 1.f : -1.f;
      rStickKnobAccum_ += dir * rate * (static_cast<float>(dtMs) / 1000.f);
      const int delta = static_cast<int>(rStickKnobAccum_);
      if (delta != 0) {
        rStickKnobAccum_ -= static_cast<float>(delta);
        const int cur = effectiveKnobValue(selectedKnob_);
        if (cur >= 0) setKnobValue(selectedKnob_, cur + delta);
      }
    } else {
      if (rStickKnobMoving_) {
        rStickKnobMoving_ = false;
        if (!liveKnobRecLatched_) {
          for (int k = 0; k < kKnobCount; ++k) {
            if ((liveKnobMask_ & (1u << k)) && !hasPointerKnob(k)) clearLiveKnob(k);
          }
          app_.invalidate();
        }
      }
      rStickKnobAccum_ = 0.f;
    }
  } else {
    if (rStickKnobMoving_) {
      rStickKnobMoving_ = false;
      if (!liveKnobRecLatched_) clearLiveKnob(-1);
    }
    rStickKnobAccum_ = 0.f;
  }
}

void DeckPanel::rightStickAxis(int axis, int16_t rawValue) {
  if (!display_.deckCanvas() || !display_.deckPanels()) return;
  const float norm = std::clamp(static_cast<float>(rawValue) / 32767.f, -1.f, 1.f);
  if (axis == 0) rStickX_ = norm;
  else if (axis == 1) rStickY_ = norm;
  else return;

  if (rightMode_ == RightMode::XyPad) {
    const float mag = std::hypot(rStickX_, rStickY_);
    constexpr float kEnter = 0.20f;
    constexpr float kExit = 0.14f;
    // While XY is locked (R3 / LOCK), freeze the locked position against stick release & movement
    // until unlocked with R3 (or CLEAR / stop).
    if (xyLatched_) {
      if (mag <= kExit) rStickXyActive_ = false;
      return;
    }
    if (!rStickXyActive_ && mag >= kEnter) {
      rStickXyActive_ = true;
      xyX_ = std::clamp(static_cast<int>(std::lround((rStickX_ + 1.f) * 0.5f * static_cast<float>(kModBox.w - 1))), 0,
                        kModBox.w - 1);
      xyY_ = std::clamp(static_cast<int>(std::lround((rStickY_ + 1.f) * 0.5f * static_cast<float>(kModBox.h - 1))), 0,
                        kModBox.h - 1);
      app_.perf().deckXyDown(xyX_, xyY_, kModBox.w, kModBox.h);
      app_.invalidate();
    } else if (rStickXyActive_) {
      if (mag <= kExit) {
        rStickXyActive_ = false;
        if (!hasPointerXy()) {
          app_.perf().deckXyUp();
          xyX_ = kModBox.w / 2;
          xyY_ = kModBox.h / 2;
        }
        app_.invalidate();
      } else {
        xyX_ = std::clamp(static_cast<int>(std::lround((rStickX_ + 1.f) * 0.5f * static_cast<float>(kModBox.w - 1))),
                          0, kModBox.w - 1);
        xyY_ = std::clamp(static_cast<int>(std::lround((rStickY_ + 1.f) * 0.5f * static_cast<float>(kModBox.h - 1))),
                          0, kModBox.h - 1);
        app_.perf().deckXyMove(xyX_, xyY_, kModBox.w, kModBox.h);
        app_.invalidate();
      }
    }
  } else {
    // KNOBS mode: discrete Left/Right flick selects which knob (CUT/RES/DEC/SND) Up/Down adjusts.
    const float ax = std::fabs(rStickX_);
    const float ay = std::fabs(rStickY_);
    if (rStickKnobDir_ == 0 && ax > 0.60f && ax > ay) {
      const int prevKnob = selectedKnob_;
      rStickKnobDir_ = (rStickX_ > 0.f) ? 1 : -1;
      selectedKnob_ = (selectedKnob_ + rStickKnobDir_ + kKnobCount) % kKnobCount;
      if (!liveKnobRecLatched_ && !hasPointerKnob(prevKnob)) clearLiveKnob(prevKnob);
      knobStickActive_ = true;
      rStickKnobAccum_ = 0.f;
      app_.invalidate();
    } else if (rStickKnobDir_ != 0 && ax < 0.35f) {
      rStickKnobDir_ = 0;
    }
  }
}

void DeckPanel::rightStickClick() {
  if (!display_.deckCanvas() || !display_.deckPanels()) return;
  if (rightMode_ == RightMode::XyPad) {
    if (xyLatched_) {
      xyLatched_ = false;
      rStickXyActive_ = false;
      if (!hasPointerXy()) {
        app_.perf().deckXyUp();
        xyX_ = kModBox.w / 2;
        xyY_ = kModBox.h / 2;
      }
      app_.toast("XY LOCK OFF");
      app_.invalidate();
    } else if (rStickXyActive_ && app_.perf().xyActive()) {
      xyLatched_ = true;
      rStickXyActive_ = false;
      app_.toast("XY LOCK ON");
      app_.invalidate();
    } else {
      rightMode_ = RightMode::Knobs;
      knobStickActive_ = true;
      rStickKnobDir_ = 0;
      rStickKnobAccum_ = 0.f;
      app_.invalidate();
    }
  } else {
    rightMode_ = RightMode::XyPad;
    rStickKnobDir_ = 0;
    rStickKnobAccum_ = 0.f;
    app_.invalidate();
  }
}

void DeckPanel::setXfadeFromX(int lx) {
  const int v = std::clamp((lx - kXfadeInnerX0) * 127 / (kXfadeInnerX1 - kXfadeInnerX0), 0, 127);
  mt::Project& p = app_.project();
  if (v == p.xfade) return;
  engine::lockProject();
  p.xfade = static_cast<uint8_t>(v);
  engine::unlockProject();
  app_.markDirty();
}

int DeckPanel::getKnobValue(int knobIdx) const {
  const int tr = app_.curTrack();
  const mt::Project& p = app_.project();
  if (!p.trackInternal(tr)) return -1;
  const mt::Instrument& inst = p.instruments[p.tracks[tr].instr % mt::kInstruments];
  switch (knobIdx) {
    case 0: return inst.cutoff;
    case 1: return inst.reso;
    case 2: return (inst.type == mt::InstrType::Fm || inst.type == mt::InstrType::Drum) ? inst.macro[0] : inst.decay;
    case 3: return inst.send;
    default: return -1;
  }
}

int DeckPanel::effectiveKnobValue(int knobIdx, bool* modulated) const {
  if (modulated) *modulated = false;
  const int tr = app_.curTrack();
  const mt::Project& p = app_.project();
  if (!p.trackInternal(tr)) return -1;
  const mt::Instrument& inst = p.instruments[p.tracks[tr].instr % mt::kInstruments];
  const int base = getKnobValue(knobIdx);
  if (base < 0) return -1;

  // If the user is actively riding/recording this knob live, show the live override value smoothly.
  if (tr == liveKnobTrack_ && (liveKnobMask_ & (1u << knobIdx))) {
    if (modulated) *modulated = liveKnobVal_[knobIdx] != base;
    return liveKnobVal_[knobIdx];
  }

  // Start with Scene A/B morphed value (matches Synth::morphT).
  int eff = base;
  if (knobIdx == 0) eff = mt::sceneTrkEff(p, tr, mt::kScnCut);
  else if (knobIdx == 1) eff = mt::sceneTrkEff(p, tr, mt::kScnRes);
  else if (knobIdx == 3) eff = mt::sceneTrkEff(p, tr, mt::kScnDly);
  if (eff != base && modulated) *modulated = true;

  // Overlay active step FX parameter lock while playing (matches Synth::fx voice lock lifecycle).
  const auto& st = app_.status();
  if (!st.playing || app_.automationMuted(tr)) return eff;

  mt::Fx targetFx = mt::Fx::None;
  switch (knobIdx) {
    case 0: targetFx = mt::Fx::FLT; break;
    case 1: targetFx = mt::Fx::RES; break;
    case 2:
      if (inst.type == mt::InstrType::Fm || inst.type == mt::InstrType::Drum) targetFx = mt::Fx::DCY;
      break;
    case 3: targetFx = mt::Fx::DLY; break;
    default: break;
  }
  if (targetFx == mt::Fx::None) return eff;

  const mt::Pattern& pt = p.patterns[st.pattern % mt::kPatterns];
  const int patLen = pt.length > 0 ? pt.length : 1;
  const int tl = (pt.trackLen[tr] && pt.trackLen[tr] < patLen) ? pt.trackLen[tr] : patLen;
  if (tl <= 0) return eff;

  const int d = mt::speedDiv(mt::toSpeed(pt.trackSpeed[tr]));
  int curStep = 0;
  if (d <= 1) {
    curStep = mt::trackStepAt(pt, tr, st.pos, st.loop, 0);
  } else {
    const uint64_t c = static_cast<uint64_t>(st.loop) * static_cast<uint64_t>(patLen) + st.pos;
    curStep = static_cast<int>(((c - c % static_cast<uint64_t>(d)) / static_cast<uint64_t>(d)) %
                               static_cast<uint64_t>(tl));
  }
  for (int back = 0; back < tl; ++back) {
    const int sIdx = (curStep - back + tl) % tl;
    const mt::Step& step = pt.steps[tr][sIdx];
    const int fxVal = mt::automationGet(step, targetFx);
    if (fxVal >= 0) {
      if (modulated) *modulated = true;
      return std::clamp(fxVal, 0, 127);
    }
    if (step.hasNote()) break;
  }
  return eff;
}

void DeckPanel::setKnobValue(int knobIdx, int value) {
  const int tr = app_.curTrack();
  mt::Project& p = app_.project();
  if (!p.trackInternal(tr)) return;
  mt::Instrument& inst = p.instruments[p.tracks[tr].instr % mt::kInstruments];
  const int v = std::clamp(value, 0, 127);
  uint8_t* field = nullptr;
  int lockIdx = -1;
  switch (knobIdx) {
    case 0:
      field = &inst.cutoff;
      lockIdx = mt::kLockFlt;
      break;
    case 1:
      field = &inst.reso;
      lockIdx = mt::kLockRes;
      break;
    case 2:
      if (inst.type == mt::InstrType::Fm || inst.type == mt::InstrType::Drum) {
        field = &inst.macro[0];
        lockIdx = mt::kMacDec;
      } else {
        field = &inst.decay;
      }
      break;
    case 3:
      field = &inst.send;
      lockIdx = mt::kLockDly;
      break;
    default: return;
  }
  const auto& st = app_.status();
  const bool rec = app_.deckRecording();
  // Live-override the synth's active & queued step locks while playing so the knob change is heard
  // immediately even over existing FX automation (instead of waiting for the next pattern pass).
  if (st.playing && lockIdx >= 0) {
    if (liveKnobTrack_ >= 0 && liveKnobTrack_ != tr) clearLiveKnob(-1);
    liveKnobTrack_ = tr;
    liveKnobMask_ |= static_cast<uint8_t>(1u << knobIdx);
    liveKnobVal_[knobIdx] = static_cast<uint8_t>(v);
    if (rec) {
      liveKnobRecLatched_ = true;
      liveKnobRecLoop_ = st.loop;
    }
    brick::setLiveLock(static_cast<uint8_t>(tr), lockIdx, static_cast<uint8_t>(v));
  }
  const bool sameBase = (*field == static_cast<uint8_t>(v));
  if (sameBase && !rec) {
    app_.invalidate();
    return;
  }
  if (sameBase && rec) {
    // Force a before != after delta so MotionLatch latches and overwrites existing step FX even
    // when the target value matches the instrument's base parameter.
    engine::lockProject();
    *field = static_cast<uint8_t>(v > 0 ? v - 1 : 1);
    engine::unlockProject();
  }
  app_.motionObserve(true, tr);
  engine::lockProject();
  *field = static_cast<uint8_t>(v);
  engine::unlockProject();
  app_.motionObserve(false);
  app_.markDirty();
}

void DeckPanel::setKnobFromY(int knobIdx, int ly) {
  const int v = std::clamp((kKnobTrackY + kKnobTrackH - ly) * 127 / kKnobTrackH, 0, 127);
  setKnobValue(knobIdx, v);
}

int DeckPanel::padMidiNote(int padIdx) const {
  const int tr = app_.curTrack();
  const mt::Project& p = app_.project();
  if (p.trackInternal(tr)) {
    const mt::Instrument& inst = p.instruments[p.tracks[tr].instr % mt::kInstruments];
    if (inst.type == mt::InstrType::Kit) {
      const int lane = (kitBank2_ ? 8 : 0) + padIdx;
      return lane < mt::kKitLanes ? inst.kit[lane].note : -1;
    }
  }
  const int base = std::clamp(padOctave_ * 12 + p.scaleRoot, 0, 120);
  return std::clamp(mt::moveDegrees(base, padIdx, p.scaleRoot, static_cast<mt::ScaleType>(p.scaleType)), 0, 127);
}

bool DeckPanel::isPadHeldNote(int note) const {
  if (note < 0) return false;
  for (const auto& s : slots_)
    if (s.active && s.target == Target::NotePad && s.note == note) return true;
  return false;
}

bool DeckPanel::pointerDown(int64_t id, int lx, int ly) {
  if (!display_.deckCanvas()) return false;
  if (!display_.deckPanels()) {
    if (hit(kDeckReturnRect, lx, ly)) {
      display_.setDeckPanels(true);
      app_.invalidate();
      return true;
    }
    return false;
  }
  if (lx < kMainW && ly < kMainH) return false;

  auto* slot = allocSlot(id);
  if (!slot) return true;
  slot->target = Target::Button;

  // --- Right panel transport & action buttons ---
  if (hit(kBtnPlay, lx, ly)) {
    app_.deckTransport();
    return true;
  }
  if (hit(kBtnRec, lx, ly)) {
    app_.deckRecord(false);
    return true;
  }
  if (hit(kBtnFill, lx, ly)) {
    slot->target = Target::Fill;
    app_.deckFill(true);
    return true;
  }
  if (hit(kBtnUndo, lx, ly)) {
    app_.deckUndo();
    return true;
  }
  if (hit(kBtnLatch, lx, ly)) {
    latch_ = !latch_;
    if (!latch_) releaseLatched();
    app_.toast(latch_ ? "DECK LATCH ON" : "DECK LATCH OFF");
    app_.invalidate();
    return true;
  }
  if (hit(kBtnFull, lx, ly)) {
    releaseAll();
    display_.setDeckPanels(false);
    app_.invalidate();
    return true;
  }

  // --- Scene A / B selectors & Crossfader ---
  if (hit(kSceneABtn, lx, ly)) {
    mt::Project& p = app_.project();
    engine::lockProject();
    p.sceneA = static_cast<uint8_t>((p.sceneA + 1) % mt::kScenes);
    engine::unlockProject();
    app_.markDirty();
    char msg[20];
    std::snprintf(msg, sizeof(msg), "SCENE A: %u", p.sceneA + 1u);
    app_.toast(msg);
    return true;
  }
  if (hit(kSceneBBtn, lx, ly)) {
    mt::Project& p = app_.project();
    engine::lockProject();
    p.sceneB = static_cast<uint8_t>((p.sceneB + 1) % mt::kScenes);
    engine::unlockProject();
    app_.markDirty();
    char msg[20];
    std::snprintf(msg, sizeof(msg), "SCENE B: %u", p.sceneB + 1u);
    app_.toast(msg);
    return true;
  }
  if (hit(kXfadeTrack, lx, ly)) {
    slot->target = Target::Xfade;
    setXfadeFromX(lx);
    return true;
  }

  // --- Lower right module tabs ---
  if (hit(kTabXy, lx, ly)) {
    rightMode_ = RightMode::XyPad;
    app_.invalidate();
    return true;
  }
  if (hit(kTabKnobs, lx, ly)) {
    rightMode_ = RightMode::Knobs;
    app_.invalidate();
    return true;
  }

  // --- Lower right module content ---
  if (hit(kModBox, lx, ly)) {
    if (rightMode_ == RightMode::XyPad) {
      slot->target = Target::XyPad;
      xyX_ = std::clamp(lx - kModBox.x, 0, kModBox.w - 1);
      xyY_ = std::clamp(ly - kModBox.y, 0, kModBox.h - 1);
      if (app_.perf().deckXyDown(xyX_, xyY_, kModBox.w, kModBox.h)) {
        if (latch_) xyLatched_ = true;
      }
      app_.invalidate();
      return true;
    } else {
      for (int k = 0; k < kKnobCount; ++k) {
        const SDL_Rect kr{kKnobX0 + k * kKnobPitch, kModBox.y + 32, kKnobW, kModBox.h - 38};
        if (hit(kr, lx, ly)) {
          slot->target = Target::Knob;
          slot->index = k;
          selectedKnob_ = k;
          setKnobFromY(k, ly);
          return true;
        }
      }
      return true;
    }
  }

  // --- Bottom bar mode buttons ---
  if (hit(kModePerf, lx, ly)) {
    bottomMode_ = BottomMode::Perf;
    app_.invalidate();
    return true;
  }
  if (hit(kModeMute, lx, ly)) {
    bottomMode_ = BottomMode::Mute;
    app_.invalidate();
    return true;
  }
  if (hit(kModePads, lx, ly)) {
    bottomMode_ = BottomMode::Pads;
    app_.invalidate();
    return true;
  }

  // --- Bottom bar right-side context buttons ---
  if (bottomMode_ == BottomMode::Perf) {
    if (hit(kCtxRight1, lx, ly)) {
      releaseLatched();
      app_.perf().allOff();
      app_.toast("PERF CLEAR");
      app_.invalidate();
      return true;
    }
  } else if (bottomMode_ == BottomMode::Mute) {
    if (hit(kCtxRight0, lx, ly)) {
      muteBank2_ = !muteBank2_;
      app_.invalidate();
      return true;
    }
    if (hit(kCtxRight1, lx, ly)) {
      muteSoloMode_ = !muteSoloMode_;
      app_.invalidate();
      return true;
    }
  } else if (bottomMode_ == BottomMode::Pads) {
    const int tr = app_.curTrack();
    const mt::Project& p = app_.project();
    const bool isKit = p.trackInternal(tr) &&
                       p.instruments[p.tracks[tr].instr % mt::kInstruments].type == mt::InstrType::Kit;
    if (isKit) {
      if (hit(kCtxRight1, lx, ly)) {
        kitBank2_ = !kitBank2_;
        app_.invalidate();
        return true;
      }
    } else {
      if (hit(kCtxRight0, lx, ly)) {
        padOctave_ = std::max(1, padOctave_ - 1);
        app_.invalidate();
        return true;
      }
      if (hit(kCtxRight1, lx, ly)) {
        padOctave_ = std::min(7, padOctave_ + 1);
        app_.invalidate();
        return true;
      }
    }
  }

  // --- Bottom 8 pads ---
  for (int i = 0; i < 8; ++i) {
    const SDL_Rect pr{kPadX0 + i * kPadPitch, kPadY, kPadW, kPadH};
    if (!hit(pr, lx, ly)) continue;
    if (bottomMode_ == BottomMode::Perf) {
      const uint8_t bit = static_cast<uint8_t>(1u << i);
      if (perfLatchMask_ & bit) {
        perfLatchMask_ &= static_cast<uint8_t>(~bit);
        app_.perf().padRelease(i);
      } else if (latch_) {
        if (app_.perf().padPress(i)) perfLatchMask_ |= bit;
      } else {
        slot->target = Target::PerfPad;
        slot->index = i;
        app_.perf().padPress(i);
      }
      app_.invalidate();
      return true;
    }
    if (bottomMode_ == BottomMode::Mute) {
      const int tr = (muteBank2_ ? 8 : 0) + i;
      if (muteSoloMode_) app_.deckToggleSolo(tr);
      else app_.deckToggleMute(tr);
      return true;
    }
    if (bottomMode_ == BottomMode::Pads) {
      const int note = padMidiNote(i);
      if (note >= 0) {
        slot->target = Target::NotePad;
        slot->index = i;
        slot->note = note;
        app_.deckNoteOn(note, 110);
      }
      return true;
    }
  }

  return true;
}

bool DeckPanel::pointerMove(int64_t id, int lx, int ly) {
  auto* slot = findSlot(id);
  if (!slot) return false;
  switch (slot->target) {
    case Target::Xfade:
      setXfadeFromX(lx);
      break;
    case Target::XyPad:
      xyX_ = std::clamp(lx - kModBox.x, 0, kModBox.w - 1);
      xyY_ = std::clamp(ly - kModBox.y, 0, kModBox.h - 1);
      app_.perf().deckXyMove(xyX_, xyY_, kModBox.w, kModBox.h);
      app_.invalidate();
      break;
    case Target::Knob:
      setKnobFromY(slot->index, ly);
      break;
    default:
      break;
  }
  return true;
}

bool DeckPanel::pointerUp(int64_t id, int, int) {
  auto* slot = findSlot(id);
  if (!slot) return false;
  releaseSlot(*slot);
  return true;
}

void DeckPanel::draw(SDL_Renderer* r, bool panelsVisible) const {
  if (!r) return;
  ensureFonts(r);

  auto drawButton = [&](const SDL_Rect& box, const char* label, bool active, uint16_t activeBg,
                        uint16_t borderColor) {
    fillRoundedRect(r, box, 10, active ? activeBg : ui::kBeatBg);
    drawRoundedBorder(r, box, 10, active ? activeBg : borderColor, active ? 2 : 1);
    drawCenteredHd(r, label, box, true, active ? ui::kBg : ui::kText);
  };
  auto drawTab = [&](const SDL_Rect& box, const char* label, bool active) {
    fillRoundedRect(r, box, 7, active ? ui::kPlayBg : ui::kBeatBg);
    drawRoundedBorder(r, box, 7, active ? ui::kCursor : ui::kDim, active ? 2 : 1);
    drawCenteredHd(r, label, box, false, active ? ui::kCursor : ui::kDim);
  };

  // Full 1200x800 mode: show a clean vertical return button in the right 40px letterbox strip.
  if (!panelsVisible) {
    fillRoundedRect(r, kDeckReturnRect, 8, ui::kBeatBg);
    drawRoundedBorder(r, kDeckReturnRect, 8, ui::kDim, 1);
    const char letters[] = {'D', 'E', 'C', 'K'};
    for (int i = 0; i < 4; ++i) {
      char s[2]{letters[i], '\0'};
      drawCenteredHd(r, s, {kDeckReturnRect.x, kDeckReturnRect.y + 24 + i * 32, kDeckReturnRect.w, 32}, true,
                     ui::kCursor);
    }
    return;
  }

  // Panel backgrounds and subtle dividers.
  fillRect(r, {kRightX, 0, kDeckW - kRightX, kDeckH}, ui::kBg);
  fillRect(r, {0, kBotY, kRightX, kDeckH - kBotY}, ui::kBg);
  const uint16_t divColor = ui::kLine ? ui::kLine : ui::kDim;
  fillRect(r, {kRightX, 0, 1, kDeckH}, divColor);
  fillRect(r, {0, kBotY, kRightX, 1}, divColor);

  const mt::Project& p = app_.project();
  const auto& st = app_.status();

  // --- Right panel: Transport & Quick Action Grid ---
  drawButton(kBtnPlay, st.playing ? "STOP" : "PLAY", st.playing, ui::kGreen, ui::kDim);
  drawButton(kBtnRec, "REC", app_.deckRecording(), ui::kRed, ui::kRed);
  drawButton(kBtnFill, "FILL", app_.deckFillActive(), ui::kYellow, ui::kDim);
  drawButton(kBtnUndo, "UNDO", false, ui::kCursor, ui::kDim);
  drawButton(kBtnLatch, "LATCH", latch_, ui::kYellow, ui::kDim);
  drawButton(kBtnFull, "FULL", false, ui::kCursor, ui::kDim);

  // --- Right panel: Scene Crossfader ---
  char buf[32];
  std::snprintf(buf, sizeof(buf), "A%u", p.sceneA + 1u);
  fillRoundedRect(r, kSceneABtn, 7, ui::kBeatBg);
  drawRoundedBorder(r, kSceneABtn, 7, ui::kCyan, 1);
  drawCenteredHd(r, buf, kSceneABtn, true, ui::kCyan);

  std::snprintf(buf, sizeof(buf), "B%u", p.sceneB + 1u);
  fillRoundedRect(r, kSceneBBtn, 7, ui::kBeatBg);
  drawRoundedBorder(r, kSceneBBtn, 7, ui::kYellow, 1);
  drawCenteredHd(r, buf, kSceneBBtn, true, ui::kYellow);

  std::snprintf(buf, sizeof(buf), "XFADE %u", p.xfade);
  drawCenteredHd(r, buf, {kSceneABtn.x + kSceneABtn.w, kSceneABtn.y, kSceneBBtn.x - (kSceneABtn.x + kSceneABtn.w),
                          kSceneABtn.h},
                 false, ui::kDim);

  fillRoundedRect(r, kXfadeTrack, 10, ui::kBeatBg);
  drawRoundedBorder(r, kXfadeTrack, 10, ui::kDim, 1);
  const int railY = kXfadeTrack.y + kXfadeTrack.h / 2 - 4;
  fillRoundedRect(r, {kXfadeInnerX0, railY, kXfadeInnerX1 - kXfadeInnerX0, 8}, 4, ui::kBg);
  const int thumbX = kXfadeInnerX0 + p.xfade * (kXfadeInnerX1 - kXfadeInnerX0) / 127;
  if (thumbX > kXfadeInnerX0 + 4) {
    fillRoundedRect(r, {kXfadeInnerX0, railY, thumbX - kXfadeInnerX0, 8}, 4, ui::kCursor);
  }
  const SDL_Rect thumb{thumbX - 14, kXfadeTrack.y + 8, 28, kXfadeTrack.h - 16};
  fillRoundedRect(r, thumb, 7, ui::kCursor);
  drawRoundedBorder(r, thumb, 7, ui::kBg, 1);

  // --- Right panel: Lower Module (XY PAD / KNOBS) ---
  drawTab(kTabXy, "XY PAD", rightMode_ == RightMode::XyPad);
  drawTab(kTabKnobs, "KNOBS", rightMode_ == RightMode::Knobs);

  fillRoundedRect(r, kModBox, 10, ui::kBeatBg);
  drawRoundedBorder(r, kModBox, 10, ui::kDim, 1);

  if (rightMode_ == RightMode::XyPad) {
    // Subtle 4x4 grid inside XY pad.
    setColor565(r, ui::kBg);
    for (int i = 1; i < 4; ++i) {
      const int gx = kModBox.x + kModBox.w * i / 4;
      const int gy = kModBox.y + kModBox.h * i / 4;
      SDL_RenderDrawLine(r, gx, kModBox.y + 6, gx, kModBox.y + kModBox.h - 7);
      SDL_RenderDrawLine(r, kModBox.x + 6, gy, kModBox.x + kModBox.w - 7, gy);
    }
    const mt::PerfFx fx = app_.perf().xyAxis(0);
    const mt::PerfFx fy = app_.perf().xyAxis(1);
    const char* xName = fx != mt::PerfFx::None ? mt::perfShort(fx) : "---";
    const char* yName = fy != mt::PerfFx::None ? mt::perfShort(fy) : "---";
    std::snprintf(buf, sizeof(buf), "Y:%s", yName);
    drawTextHd(r, buf, kModBox.x + 12, kModBox.y + 10, true, fy != mt::PerfFx::None ? ui::kCyan : ui::kDim);
    std::snprintf(buf, sizeof(buf), "X:%s", xName);
    drawTextHd(r, buf, kModBox.x + 12, kModBox.y + kModBox.h - 36, true,
               fx != mt::PerfFx::None ? ui::kYellow : ui::kDim);
    if (xyLatched_) {
      drawTextHd(r, "LOCK", kModBox.x + kModBox.w - 70, kModBox.y + 10, true, ui::kYellow);
    } else if (!st.playing) {
      drawCenteredHd(r, "PRESS PLAY", kModBox, true, ui::kDim);
    }
    // Smooth crosshair & anti-aliased glowing touch circle.
    const int cx = kModBox.x + xyX_;
    const int cy = kModBox.y + xyY_;
    const bool active = app_.perf().xyActive();
    setColor565(r, active ? ui::kYellow : ui::kDim);
    SDL_RenderDrawLine(r, cx, kModBox.y + 6, cx, kModBox.y + kModBox.h - 7);
    SDL_RenderDrawLine(r, kModBox.x + 6, cy, kModBox.x + kModBox.w - 7, cy);
    if (active) fillCircleAA(r, cx, cy, 24, ui::kYellow, 75);
    fillCircleAA(r, cx, cy, active ? 15 : 9, active ? ui::kYellow : ui::kCursor, 255);
    fillCircleAA(r, cx, cy, active ? 6 : 3, ui::kBg, 255);
  } else {
    const int tr = app_.curTrack();
    const bool internal = p.trackInternal(tr);
    const mt::Instrument& inst = p.instruments[p.tracks[tr].instr % mt::kInstruments];
    std::snprintf(buf, sizeof(buf), "T%d  %s", tr + 1, internal ? inst.name : "MIDI TRACK");
    drawTextHd(r, buf, kModBox.x + 14, kModBox.y + 10, true, internal ? ui::kCursor : ui::kDim);

    static constexpr const char* kLabels[kKnobCount] = {"CUT", "RES", "DEC", "SND"};
    const uint16_t colors[kKnobCount] = {ui::kCyan, ui::kYellow, ui::kGreen, ui::kCursor};
    for (int k = 0; k < kKnobCount; ++k) {
      const int kx = kKnobX0 + k * kKnobPitch;
      const SDL_Rect track{kx, kKnobTrackY, kKnobW, kKnobTrackH};
      const bool sel = knobStickActive_ && k == selectedKnob_;
      fillRoundedRect(r, track, 8, ui::kBg);
      drawRoundedBorder(r, track, 8, sel ? colors[k] : ui::kDim, sel ? 2 : 1);
      if (internal) {
        bool modulated = false;
        const int baseVal = std::max(0, getKnobValue(k));
        const int effVal = std::max(0, effectiveKnobValue(k, &modulated));
        const int fh = effVal * (kKnobTrackH - 6) / 127;
        if (fh > 4) {
          fillRoundedRect(r, {kx + 3, kKnobTrackY + kKnobTrackH - 3 - fh, kKnobW - 6, fh}, 5, colors[k]);
        }
        if (modulated && effVal != baseVal) {
          const int by = kKnobTrackY + kKnobTrackH - 3 - baseVal * (kKnobTrackH - 6) / 127;
          fillRect(r, {kx + 5, by, kKnobW - 10, 2}, ui::kText);
        }
        std::snprintf(buf, sizeof(buf), "%d", effVal);
        drawCenteredHd(r, buf, {kx, kKnobTrackY + kKnobTrackH + 4, kKnobW, 20}, false,
                       modulated ? colors[k] : ui::kText);
      }
      drawCenteredHd(r, kLabels[k], {kx, kKnobTrackY + kKnobTrackH + 24, kKnobW, 28}, true,
                     internal ? colors[k] : ui::kDim);
    }
  }

  // --- Bottom bar: Mode tabs & context controls ---
  drawTab(kModePerf, "PERF", bottomMode_ == BottomMode::Perf);
  drawTab(kModeMute, "MUTE", bottomMode_ == BottomMode::Mute);
  drawTab(kModePads, "PADS", bottomMode_ == BottomMode::Pads);

  const int curTr = app_.curTrack();
  if (bottomMode_ == BottomMode::Perf) {
    drawTextHd(r, st.playing ? "HOLD OR LATCH FX (MULTITOUCH)" : "PRESS PLAY FOR PERF FX", kBotStatusX, kBotStatusY,
               false, ui::kDim);
    drawTab(kCtxRight1, "CLEAR", app_.perf().heldCount() > 0);
  } else if (bottomMode_ == BottomMode::Mute) {
    drawTextHd(r, muteSoloMode_ ? "TAP PAD TO SOLO TRACK" : "TAP PAD TO MUTE TRACK", kBotStatusX, kBotStatusY, false,
               ui::kDim);
    drawTab(kCtxRight0, muteBank2_ ? "TRK 9-16" : "TRK 1-8", muteBank2_);
    drawTab(kCtxRight1, muteSoloMode_ ? "MODE:SOLO" : "MODE:MUTE", muteSoloMode_);
  } else {
    const bool isKit = p.trackInternal(curTr) &&
                       p.instruments[p.tracks[curTr].instr % mt::kInstruments].type == mt::InstrType::Kit;
    if (isKit) {
      std::snprintf(buf, sizeof(buf), "T%d KIT  %s", curTr + 1, kitBank2_ ? "LANES 9-16" : "LANES 1-8");
      drawTextHd(r, buf, kBotStatusX, kBotStatusY, false, ui::kCursor);
      drawTab(kCtxRight1, kitBank2_ ? "PAD 9-16" : "PAD 1-8", kitBank2_);
    } else {
      char rootTxt[4];
      mt::noteName(static_cast<uint8_t>(std::clamp(padOctave_ * 12 + p.scaleRoot, 0, 127)), rootTxt);
      std::snprintf(buf, sizeof(buf), "T%d %s %s", curTr + 1, rootTxt,
                    mt::scaleName(static_cast<mt::ScaleType>(p.scaleType)));
      drawTextHd(r, buf, kBotStatusX, kBotStatusY, false, ui::kCursor);
      drawTab(kCtxRight0, "OCT -", false);
      drawTab(kCtxRight1, "OCT +", false);
    }
  }

  // --- Bottom bar: 8 Big Rounded Touch Pads ---
  for (int i = 0; i < 8; ++i) {
    const SDL_Rect pr{kPadX0 + i * kPadPitch, kPadY, kPadW, kPadH};
    if (bottomMode_ == BottomMode::Perf) {
      const mt::PerfFx fx = static_cast<mt::PerfFx>(p.perfMap[i]);
      const bool assigned = fx != mt::PerfFx::None && fx < mt::PerfFx::Count;
      const bool held = app_.perf().isHeldPad(i);
      const bool latched = (perfLatchMask_ & (1u << i)) != 0;
      fillRoundedRect(r, pr, 10, held ? ui::kYellow : ui::kBeatBg);
      drawRoundedBorder(r, pr, 10, held ? ui::kYellow : (assigned ? ui::kCursor : ui::kDim), held ? 2 : 1);
      std::snprintf(buf, sizeof(buf), "%d", i + 1);
#ifdef __SWITCH__
      drawTextHd(r, buf, pr.x + 8, pr.y + 4, false, held ? ui::kBg : ui::kDim);
      if (latched) drawTextHd(r, "LOCK", pr.x + pr.w - 42, pr.y + 4, false, held ? ui::kBg : ui::kYellow);
      const char* name = assigned ? mt::perfShort(fx) : "---";
      drawCenteredHd(r, name, pr, true, held ? ui::kBg : (assigned ? ui::kText : ui::kDim), 0);
      if (assigned) {
        char val[12];
        const int depth = held ? app_.perf().stack().depth(fx) : p.perfDepth[i];
        mt::perfValue(fx, depth, val, sizeof(val));
        drawCenteredHd(r, val, {pr.x, pr.y + pr.h - 21, pr.w, 18}, false, held ? ui::kBg : ui::kDim);
      }
#else
      drawTextHd(r, buf, pr.x + 10, pr.y + 6, false, held ? ui::kBg : ui::kDim);
      if (latched) drawTextHd(r, "LOCK", pr.x + pr.w - 44, pr.y + 6, false, held ? ui::kBg : ui::kYellow);
      const char* name = assigned ? mt::perfShort(fx) : "---";
      drawCenteredHd(r, name, pr, true, held ? ui::kBg : (assigned ? ui::kText : ui::kDim), 2);
      if (assigned) {
        char val[12];
        const int depth = held ? app_.perf().stack().depth(fx) : p.perfDepth[i];
        mt::perfValue(fx, depth, val, sizeof(val));
        drawCenteredHd(r, val, {pr.x, pr.y + pr.h - 26, pr.w, 22}, false, held ? ui::kBg : ui::kDim);
      }
#endif
    } else if (bottomMode_ == BottomMode::Mute) {
      const int tr = (muteBank2_ ? 8 : 0) + i;
      const mt::TrackCfg& tc = p.tracks[tr];
      const bool isCur = tr == curTr;
      uint16_t bg = ui::kBeatBg;
      uint16_t fg = ui::kText;
      if (tc.solo) {
        bg = ui::kYellow;
        fg = ui::kBg;
      } else if (tc.mute) {
        bg = ui::kRed;
        fg = ui::kBg;
      }
      fillRoundedRect(r, pr, 10, bg);
      drawRoundedBorder(r, pr, 10, isCur ? ui::kCyan : ui::kDim, isCur ? 2 : 1);
      std::snprintf(buf, sizeof(buf), "T%d", tr + 1);
#ifdef __SWITCH__
      drawCenteredHd(r, buf, {pr.x, pr.y + 4, pr.w, 26}, true, fg);
      drawCenteredHd(r, tc.name, {pr.x, pr.y + 32, pr.w, 20}, false, fg);
      const char* state = tc.solo ? "SOLO" : (tc.mute ? "MUTE" : "ON");
      drawCenteredHd(r, state, {pr.x, pr.y + pr.h - 22, pr.w, 20}, false, tc.solo || tc.mute ? fg : ui::kGreen);
#else
      drawCenteredHd(r, buf, {pr.x, pr.y + 8, pr.w, 32}, true, fg);
      drawCenteredHd(r, tc.name, {pr.x, pr.y + 44, pr.w, 24}, false, fg);
      const char* state = tc.solo ? "SOLO" : (tc.mute ? "MUTE" : "ON");
      drawCenteredHd(r, state, {pr.x, pr.y + pr.h - 28, pr.w, 22}, false, tc.solo || tc.mute ? fg : ui::kGreen);
#endif
    } else {
      const int note = padMidiNote(i);
      const bool held = isPadHeldNote(note);
      fillRoundedRect(r, pr, 10, held ? ui::kCyan : ui::kBeatBg);
      drawRoundedBorder(r, pr, 10, held ? ui::kCyan : ui::kCursor, held ? 2 : 1);
      std::snprintf(buf, sizeof(buf), "%d", i + 1);
      drawTextHd(r, buf, pr.x + 10, pr.y + 6, false, held ? ui::kBg : ui::kDim);
      if (note >= 0) {
        char ntxt[4];
        mt::noteName(static_cast<uint8_t>(note), ntxt);
        drawCenteredHd(r, ntxt, pr, true, held ? ui::kBg : ui::kText, 4);
      } else {
        drawCenteredHd(r, "---", pr, true, ui::kDim, 4);
      }
    }
  }
}

}  // namespace brick
