#include "hw/lgfx_config.h"
#include "brick/display_profile.h"
#include "hd_font.h"
#include "ui/opal_font.h"
#include "ui/theme.h"
#include "rg35xxsp/sp_font.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace fonts {
const lgfx::IFont AsciiFont8x16 = ui::kOpalFont;
const lgfx::IFont Font0{ui::kOpalFontBitmap, ui::kOpalFontInfo, 6, 8, 7};
}  // namespace fonts

namespace {
// Round logical edges to physical pixel boundaries, including negative text anchors.
int sharpCoord(int p, int logical, int physical) {
  const int magnitude = (std::abs(p) * physical + logical / 2) / logical;
  return p < 0 ? -magnitude : magnitude;
}
int sharpX(int x) { return sharpCoord(x, LGFX::width, LGFX::sharpWidth); }
int sharpY(int y) { return sharpCoord(y, LGFX::height, LGFX::sharpHeight); }
bool spDisplaySize(SDL_Renderer* renderer) {
  int width = 0, height = 0;
  return SDL_GetRendererOutputSize(renderer, &width, &height) == 0 &&
         width == rg35xxsp::kDisplayWidth && height == rg35xxsp::kDisplayHeight;
}
inline uint16_t blend565(uint16_t bg, uint16_t fg, int a) {
  if (a >= 15) return fg;
  if (a <= 0) return bg;
  const int ia = 15 - a;
  const int r = (((fg >> 11) & 0x1F) * a + ((bg >> 11) & 0x1F) * ia + 7) / 15;
  const int g = (((fg >> 5) & 0x3F) * a + ((bg >> 5) & 0x3F) * ia + 7) / 15;
  const int b = ((fg & 0x1F) * a + (bg & 0x1F) * ia + 7) / 15;
  return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}
bool wantHdText(bool deckCanvas, bool sharpRequested, SDL_Renderer* renderer) {
  if (const char* env = SDL_getenv("DTRK_HD")) {
    if (std::strcmp(env, "0") == 0) return false;
    if (std::strcmp(env, "1") == 0) return true;
  }
  if (deckCanvas) return true;
  if (sharpRequested && spDisplaySize(renderer)) return false;
#if defined(__x86_64__) || defined(_M_X64) || defined(__APPLE__) || defined(__SWITCH__)
  return true;
#else
  return false;
#endif
}
}  // namespace

bool LGFX::begin(bool fullscreen, bool headless, bool deckCanvas) {
  lines_.resize(width * height);
  native_.resize(width * height);
  deckCanvas_ = deckCanvas;
  deckPanels_ = true;
  fullscreen_ = fullscreen;
  if (!headless) {
    const char* mode = SDL_getenv(rg35xxsp::kNativeTextOption);
    const bool requested = !deckCanvas_ && mode && std::strcmp(mode, "1") == 0;
    const int winW = deckCanvas_ ? deckWidth : (requested ? rg35xxsp::kDisplayWidth : brick::kWindowedWidth);
    const int winH = deckCanvas_ ? deckHeight : (requested ? rg35xxsp::kDisplayHeight : brick::kWindowedHeight);
    window_ = SDL_CreateWindow("D-TRK", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, winW, winH,
                               fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_RESIZABLE);
    if (!window_) return false;
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer_) renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer_) return false;
    if (!createTextures(requested)) return false;
  }
  composite_ = std::make_unique<LGFX_Sprite>(this);
  composite_->createSprite(width, height);
  return true;
}
bool LGFX::createTextures(bool requested) {
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, brick::kDefaultScaleQuality);
  const int logW = deckCanvas_ ? deckWidth : width;
  const int logH = deckCanvas_ ? deckHeight : height;
  if (SDL_RenderSetLogicalSize(renderer_, logW, logH) != 0) return false;
  texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, width, height);
  if (!texture_) return false;
  if (wantHdText(deckCanvas_, requested, renderer_)) {
    SDL_SetTextureScaleMode(texture_, SDL_ScaleModeLinear);
    hdTexture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, hdWidth, hdHeight);
    if (hdTexture_) {
      SDL_SetTextureScaleMode(hdTexture_, SDL_ScaleModeLinear);
      native_.resize(hdWidth * hdHeight);
    }
  } else if (requested && spDisplaySize(renderer_)) {
    sharpTexture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                                      sharpWidth, sharpHeight);
    if (sharpTexture_) {
      SDL_SetTextureScaleMode(sharpTexture_, SDL_ScaleModeNearest);
      native_.resize(sharpWidth * sharpHeight);
    }
  }
  return true;
}
void LGFX::setDeckPanels(bool show) {
  if (!deckCanvas_ || deckPanels_ == show) return;
  deckPanels_ = show;
}
void LGFX::toggleFullscreen() {
  if (!window_) return;
  fullscreen_ = !fullscreen_;
  SDL_SetWindowFullscreen(window_, fullscreen_ ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}
void LGFX::enableGamescopeMultitouch() {
#ifdef __linux__
  // In SteamOS Gaming Mode (Gamescope), Steam switches STEAM_TOUCH_CLICK_MODE to 1 (left-click mouse
  // emulation) when a non-Steam app launches, blocking multitouch. Setting the X11 root atom to 4
  // (Passthrough) restores native 10-finger multitouch via SDL_FINGER* without extra build deps.
  if (!SDL_getenv("GAMESCOPE_WAYLAND_DISPLAY")) return;
  void* x11 = SDL_LoadObject("libX11.so.6");
  if (!x11) return;
  using XOpenDisplayFn = void* (*)(const char*);
  using XDefaultRootWindowFn = unsigned long (*)(void*);
  using XInternAtomFn = unsigned long (*)(void*, const char*, int);
  using XChangePropertyFn = int (*)(void*, unsigned long, unsigned long, unsigned long, int, int,
                                    const unsigned char*, int);
  using XFlushFn = int (*)(void*);
  using XCloseDisplayFn = int (*)(void*);
  auto openDisp = reinterpret_cast<XOpenDisplayFn>(SDL_LoadFunction(x11, "XOpenDisplay"));
  auto rootWin = reinterpret_cast<XDefaultRootWindowFn>(SDL_LoadFunction(x11, "XDefaultRootWindow"));
  auto internAtom = reinterpret_cast<XInternAtomFn>(SDL_LoadFunction(x11, "XInternAtom"));
  auto changeProp = reinterpret_cast<XChangePropertyFn>(SDL_LoadFunction(x11, "XChangeProperty"));
  auto flushDisp = reinterpret_cast<XFlushFn>(SDL_LoadFunction(x11, "XFlush"));
  auto closeDisp = reinterpret_cast<XCloseDisplayFn>(SDL_LoadFunction(x11, "XCloseDisplay"));
  if (!openDisp || !rootWin || !internAtom || !changeProp || !flushDisp || !closeDisp) {
    SDL_UnloadObject(x11);
    return;
  }
  const char* curDisp = SDL_getenv("DISPLAY");
  const char* targets[2] = {":0", (curDisp && std::strcmp(curDisp, ":0") != 0) ? curDisp : nullptr};
  for (const char* name : targets) {
    if (!name) continue;
    void* dpy = openDisp(name);
    if (!dpy) continue;
    const unsigned long atom = internAtom(dpy, "STEAM_TOUCH_CLICK_MODE", 0);
    if (atom) {
      constexpr unsigned long kXaCardinal = 6;
      constexpr int kPropModeReplace = 0;
      const unsigned long mode = 4;  // Passthrough (native multitouch)
      changeProp(dpy, rootWin(dpy), atom, kXaCardinal, 32, kPropModeReplace,
                 reinterpret_cast<const unsigned char*>(&mode), 1);
      flushDisp(dpy);
    }
    closeDisp(dpy);
  }
  SDL_UnloadObject(x11);
#endif
}
SDL_Rect LGFX::trackerRect() const {
  if (!deckCanvas_) return {0, 0, width, height};
#ifdef __SWITCH__
  if (deckPanels_) return {0, 0, 900, 600};
  return {100, 0, 1080, 720};
#else
  if (deckPanels_) return {0, 0, 960, 640};
  return {40, 0, 1200, 800};
#endif
}
bool LGFX::windowToLogical(float normX, float normY, int& lx, int& ly) const {
  const int logW = deckCanvas_ ? deckWidth : width;
  const int logH = deckCanvas_ ? deckHeight : height;
  int outW = logW, outH = logH;
  if (renderer_) SDL_GetRendererOutputSize(renderer_, &outW, &outH);
  if (outW <= 0 || outH <= 0) return false;
  const float px = normX * static_cast<float>(outW);
  const float py = normY * static_cast<float>(outH);
  const float scale = std::min(static_cast<float>(outW) / static_cast<float>(logW),
                               static_cast<float>(outH) / static_cast<float>(logH));
  if (scale <= 0.f) return false;
  const float offX = (static_cast<float>(outW) - static_cast<float>(logW) * scale) * 0.5f;
  const float offY = (static_cast<float>(outH) - static_cast<float>(logH) * scale) * 0.5f;
  lx = static_cast<int>(std::lround((px - offX) / scale));
  ly = static_cast<int>(std::lround((py - offY) / scale));
  return lx >= 0 && lx < logW && ly >= 0 && ly < logH;
}
bool LGFX::mapToTracker(int lx, int ly, int& tx, int& ty) const {
  const SDL_Rect r = trackerRect();
  if (lx < r.x || lx >= r.x + r.w || ly < r.y || ly >= r.y + r.h) return false;
  tx = (lx - r.x) * width / r.w;
  ty = (ly - r.y) * height / r.h;
  tx = std::clamp(tx, 0, width - 1);
  ty = std::clamp(ty, 0, height - 1);
  return true;
}
LGFX::~LGFX() {
  if (hdTexture_) SDL_DestroyTexture(hdTexture_);
  if (sharpTexture_) SDL_DestroyTexture(sharpTexture_);
  if (texture_) SDL_DestroyTexture(texture_);
  if (renderer_) SDL_DestroyRenderer(renderer_);
  if (window_) SDL_DestroyWindow(window_);
}
bool LGFX::getTouch(int32_t* x, int32_t* y) {
  *x = touchX_;
  *y = touchY_;
  return pressed_;
}
void LGFX::touch(int x, int y, bool pressed) {
  // SDL_RenderSetLogicalSize converts mouse events, including letterboxing.
  touchX_ = x;
  touchY_ = y;
  pressed_ = pressed;
}
void LGFX::present(const uint16_t* frame, const uint16_t* sharp, const uint16_t* hd) {
  if (!frame) return;
  if (overlay) {
    auto* composite = static_cast<uint16_t*>(composite_->getBuffer());
    std::copy_n(frame, width * height, composite);
    if (sharp && !composite_->sharpPixels_.empty())
      std::copy_n(sharp, sharpWidth * sharpHeight, composite_->sharpPixels_.data());
    if (hd && !composite_->hdPixels_.empty())
      std::copy_n(hd, hdWidth * hdHeight, composite_->hdPixels_.data());
    overlay(*composite_);
    frame = composite;
    if (sharp && !composite_->sharpPixels_.empty()) sharp = composite_->sharpPixels_.data();
    if (hd && !composite_->hdPixels_.empty()) hd = composite_->hdPixels_.data();
  }
  const bool drawHd = hd && hdTexture_;
  if (drawHd) {
    const uint16_t* src = hd;
    if (inverted_ || idleColor_) {
      const int pixels = hdWidth * hdHeight;
      for (int i = 0; i < pixels; ++i) {
        uint16_t v = hd[i];
        if (idleColor_)
          v = ((v & 0x8000) ? 0xf800 : 0) | ((v & 0x0400) ? 0x07e0 : 0) | ((v & 0x0010) ? 0x001f : 0);
        native_[i] = inverted_ ? static_cast<uint16_t>(~v) : v;
      }
      src = native_.data();
    }
    SDL_UpdateTexture(hdTexture_, nullptr, src, hdWidth * sizeof(uint16_t));
    copyFrame(false, true);
    SDL_RenderPresent(renderer_);
    return;
  }
  const bool drawSharp = sharp && sharpTexture_ && spDisplaySize(renderer_);
  const uint16_t* source = drawSharp ? sharp : frame;
  const int pixels = drawSharp ? sharpWidth * sharpHeight : width * height;
  for (int i = 0; i < pixels; ++i) {
    uint16_t v = SDL_SwapBE16(source[i]);
    if (idleColor_)
      v = ((v & 0x8000) ? 0xf800 : 0) | ((v & 0x0400) ? 0x07e0 : 0) | ((v & 0x0010) ? 0x001f : 0);
    native_[i] = inverted_ ? static_cast<uint16_t>(~v) : v;
  }
  SDL_Texture* texture = drawSharp ? sharpTexture_ : texture_;
  if (!texture) return;
  SDL_UpdateTexture(texture, nullptr, native_.data(), (drawSharp ? sharpWidth : width) * sizeof(uint16_t));
  copyFrame(drawSharp, false);
  SDL_RenderPresent(renderer_);
}

void LGFX::copyFrame(bool sharp, bool hd) {
  if (deckCanvas_) {
    const uint16_t bg = ui::kBg;
    const uint8_t r = static_cast<uint8_t>(((bg >> 11) & 0x1F) * 255 / 31);
    const uint8_t g = static_cast<uint8_t>(((bg >> 5) & 0x3F) * 255 / 63);
    const uint8_t b = static_cast<uint8_t>((bg & 0x1F) * 255 / 31);
    SDL_SetRenderDrawColor(renderer_, r, g, b, 255);
  } else {
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
  }
  SDL_RenderClear(renderer_);
  if (deckCanvas_) {
    const SDL_Rect dst = trackerRect();
    SDL_RenderCopy(renderer_, hd ? hdTexture_ : texture_, nullptr, &dst);
    if (deckOverlay) deckOverlay(renderer_, deckPanels_);
  } else if (sharp) {
    // Present this raster 1:1. Keep SDL's logical viewport for pointing and the PERF fallback.
    float sx, sy;
    SDL_RenderGetScale(renderer_, &sx, &sy);
    SDL_RenderSetScale(renderer_, 1.f, 1.f);
    const SDL_Rect dst{0, 0, sharpWidth, sharpHeight};
    SDL_RenderCopy(renderer_, sharpTexture_, nullptr, &dst);
    SDL_RenderSetScale(renderer_, sx, sy);
  } else {
    SDL_RenderCopy(renderer_, hd ? hdTexture_ : texture_, nullptr, nullptr);
  }
}

void LGFX::pushImageDMA(int x, int y, int w, int h, const lgfx::swap565_t* data) {
  if (x < 0 || y < 0 || w < 0 || h < 0 || x + w > width || y + h > height) return;
  for (int row = 0; row < h; ++row) std::copy_n(data + row * w, w, lines_.data() + (row + y) * width + x);
}

void* LGFX_Sprite::createSprite(int w, int h) {
  width_ = w;
  height_ = h;
  pixels_.resize(w * h);
  if (display_->sharpText() && w == LGFX::width && h == LGFX::height)
    sharpPixels_.resize(LGFX::sharpWidth * LGFX::sharpHeight);
  else
    sharpPixels_.clear();
  if (display_->hdText() && w == LGFX::width && h == LGFX::height)
    hdPixels_.resize(LGFX::hdWidth * LGFX::hdHeight);
  else
    hdPixels_.clear();
  clearClipRect();
  return pixels_.data();
}
void LGFX_Sprite::setClipRect(int x, int y, int w, int h) {
  SDL_Rect requested{x, y, w, h}, bounds{0, 0, width_, height_};
  SDL_IntersectRect(&requested, &bounds, &clip_);
}
void LGFX_Sprite::fillRect(int x, int y, int w, int h, uint16_t color) {
  SDL_Rect requested{x, y, w, h}, area{};
  if (!SDL_IntersectRect(&clip_, &requested, &area)) return;
  uint16_t* dst = pixels_.data() + area.y * width_ + area.x;
  const uint16_t value = SDL_SwapBE16(color);
  for (int row = 0; row < area.h; ++row) {
    std::fill_n(dst, area.w, value);
    if (row + 1 < area.h) dst += width_;
  }
  if (!sharpPixels_.empty()) {
    const int left = sharpX(area.x), right = sharpX(area.x + area.w);
    const int top = sharpY(area.y), bottom = sharpY(area.y + area.h);
    for (int row = top; row < bottom; ++row)
      std::fill_n(sharpPixels_.data() + row * LGFX::sharpWidth + left, right - left, value);
  }
  if (!hdPixels_.empty() && !suppressHd_) {
    const int left = area.x * 2, right = (area.x + area.w) * 2;
    const int top = area.y * 2, bottom = (area.y + area.h) * 2;
    for (int row = top; row < bottom; ++row)
      std::fill_n(hdPixels_.data() + row * LGFX::hdWidth + left, right - left, color);
  }
}
void LGFX_Sprite::blendHdPixel(int px, int py, uint16_t color, int alpha15) {
  if (alpha15 <= 0) return;
  if (px < clip_.x * 2 || px >= (clip_.x + clip_.w) * 2 || py < clip_.y * 2 || py >= (clip_.y + clip_.h) * 2) return;
  uint16_t& dst = hdPixels_[py * LGFX::hdWidth + px];
  dst = blend565(dst, color, alpha15);
}
void LGFX_Sprite::drawHdLine(int x1, int y1, int x2, int y2, uint16_t color) {
  // Smooth Xiaolin Wu anti-aliased line at 2x HD resolution.
  float fx0 = x1 * 2.f + 0.5f, fy0 = y1 * 2.f + 0.5f;
  float fx1 = x2 * 2.f + 0.5f, fy1 = y2 * 2.f + 0.5f;
  const bool steep = std::fabs(fy1 - fy0) > std::fabs(fx1 - fx0);
  if (steep) {
    std::swap(fx0, fy0);
    std::swap(fx1, fy1);
  }
  if (fx0 > fx1) {
    std::swap(fx0, fx1);
    std::swap(fy0, fy1);
  }
  const float dx = fx1 - fx0;
  const float dy = fy1 - fy0;
  const float grad = dx < 1e-4f ? 0.f : dy / dx;
  auto plot = [&](int px, int py, float cov) {
    const int a = std::clamp(static_cast<int>(std::lround(cov * 15.f)), 0, 15);
    if (steep) blendHdPixel(py, px, color, a);
    else blendHdPixel(px, py, color, a);
  };
  const int ix0 = static_cast<int>(std::floor(fx0));
  const int ix1 = static_cast<int>(std::floor(fx1));
  float intery = fy0 + grad * (static_cast<float>(ix0) - fx0);
  for (int x = ix0; x <= ix1; ++x) {
    const int iy = static_cast<int>(std::floor(intery));
    const float f = intery - static_cast<float>(iy);
    plot(x, iy, 1.f - f);
    plot(x, iy + 1, f);
    // Slight thickness (+0.35 on neighbors) keeps thin scope/waveform lines vivid on 1280x800.
    if (f < 0.5f) plot(x, iy - 1, (0.5f - f) * 0.5f);
    else plot(x, iy + 2, (f - 0.5f) * 0.5f);
    intery += grad;
  }
}
void LGFX_Sprite::drawHdCircle(int cx, int cy, int r, uint16_t color) {
  const float fcx = cx * 2.f + 0.5f;
  const float fcy = cy * 2.f + 0.5f;
  const float fr = r * 2.f + 0.5f;
  const int x0 = static_cast<int>(std::floor(fcx - fr - 1.f));
  const int x1 = static_cast<int>(std::ceil(fcx + fr + 1.f));
  const int y0 = static_cast<int>(std::floor(fcy - fr - 1.f));
  const int y1 = static_cast<int>(std::ceil(fcy + fr + 1.f));
  for (int py = y0; py <= y1; ++py) {
    const float dy = static_cast<float>(py) - fcy;
    for (int px = x0; px <= x1; ++px) {
      const float dx = static_cast<float>(px) - fcx;
      const float dist = std::sqrt(dx * dx + dy * dy);
      const float cov = std::clamp(fr + 0.5f - dist, 0.f, 1.f);
      if (cov > 0.f) blendHdPixel(px, py, color, static_cast<int>(std::lround(cov * 15.f)));
    }
  }
}
void LGFX_Sprite::drawHdString(const char* text, int x, int y, uint16_t color) {
  const int clipL = clip_.x * 2, clipR = (clip_.x + clip_.w) * 2;
  const int clipT = clip_.y * 2, clipB = (clip_.y + clip_.h) * 2;
  int gx = x * 2;
  const int gy = y * 2;
  const int firstRow = std::max(0, clipT - gy);
  const int endRow = std::min(brick::kHdFontH, clipB - gy);
  if (firstRow >= endRow) return;
  for (; *text && gx < clipR; ++text, gx += brick::kHdFontW) {
    const auto ch = static_cast<unsigned char>(*text);
    if (ch == ' ') continue;
    const uint8_t* glyph = brick::kHdFont[(ch >= 32 && ch <= 126) ? ch - 32 : '?' - 32];
    const int firstCol = std::max(0, clipL - gx);
    const int endCol = std::min(brick::kHdFontW, clipR - gx);
    if (firstCol >= endCol) continue;
    for (int row = firstRow; row < endRow; ++row) {
      const uint8_t* srcRow = glyph + row * brick::kHdFontStride;
      uint16_t* dstRow = hdPixels_.data() + (gy + row) * LGFX::hdWidth + gx;
      for (int col = firstCol; col < endCol; ++col) {
        const uint8_t pair = srcRow[col >> 1];
        const int a = (col & 1) ? (pair & 0x0F) : (pair >> 4);
        if (a) dstRow[col] = blend565(dstRow[col], color, a);
      }
    }
  }
}
void LGFX_Sprite::drawRect(int x, int y, int w, int h, uint16_t c) {
  drawFastHLine(x, y, w, c);
  drawFastHLine(x, y + h - 1, w, c);
  drawFastVLine(x, y, h, c);
  drawFastVLine(x + w - 1, y, h, c);
}
void LGFX_Sprite::drawLine(int x, int y, int x2, int y2, uint16_t c) {
  if (!hdPixels_.empty()) drawHdLine(x, y, x2, y2, c);
  const bool prev = suppressHd_;
  suppressHd_ = true;
  int dx = std::abs(x2 - x), dy = -std::abs(y2 - y), err = dx + dy;
  int sx = x < x2 ? 1 : -1, sy = y < y2 ? 1 : -1;
  for (;;) {
    fillRect(x, y, 1, 1, c);
    if (x == x2 && y == y2) {
      suppressHd_ = prev;
      return;
    }
    const int twice = 2 * err;
    if (twice >= dy) {
      err += dy;
      x += sx;
    }
    if (twice <= dx) {
      err += dx;
      y += sy;
    }
  }
}
void LGFX_Sprite::drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
  r = std::min({r, w / 2, h / 2});
  drawFastHLine(x + r, y, w - 2 * r, c);
  drawFastHLine(x + r, y + h - 1, w - 2 * r, c);
  drawFastVLine(x, y + r, h - 2 * r, c);
  drawFastVLine(x + w - 1, y + r, h - 2 * r, c);
  for (int t = 0; t <= r; ++t) {
    int u = static_cast<int>(std::lround(std::sqrt(r * r - t * t)));
    for (int sx : {-1, 1})
      for (int sy : {-1, 1}) {
        int cx = sx < 0 ? x + r : x + w - 1 - r, cy = sy < 0 ? y + r : y + h - 1 - r;
        fillRect(cx + sx * t, cy + sy * u, 1, 1, c);
        fillRect(cx + sx * u, cy + sy * t, 1, 1, c);
      }
  }
}
void LGFX_Sprite::fillCircle(int x, int y, int r, uint16_t c) {
  if (!hdPixels_.empty()) drawHdCircle(x, y, r, c);
  const bool prev = suppressHd_;
  suppressHd_ = true;
  for (int dy = -r; dy <= r; ++dy) {
    int dx = static_cast<int>(std::sqrt(r * r - dy * dy));
    drawFastHLine(x - dx, y + dy, 2 * dx + 1, c);
  }
  suppressHd_ = prev;
}
void LGFX_Sprite::fillTriangle(int x, int y, int x2, int y2, int x3, int y3, uint16_t c) {
  auto edge = [](int ax, int ay, int bx, int by, int px, int py) {
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
  };
  for (int py = std::min({y, y2, y3}); py <= std::max({y, y2, y3}); ++py) {
    for (int px = std::min({x, x2, x3}); px <= std::max({x, x2, x3}); ++px) {
      int a = edge(x, y, x2, y2, px, py), b = edge(x2, y2, x3, y3, px, py), d = edge(x3, y3, x, y, px, py);
      if ((a >= 0 && b >= 0 && d >= 0) || (a <= 0 && b <= 0 && d <= 0)) fillRect(px, py, 1, 1, c);
    }
  }
}
void LGFX_Sprite::drawSharpString(const char* text, int x, int y, uint16_t color) {
  const int left = sharpX(clip_.x), right = sharpX(clip_.x + clip_.w);
  const int top = sharpY(clip_.y), bottom = sharpY(clip_.y + clip_.h);
  const int anchorY = sharpY(y);
  const int firstRow = std::max(0, top - anchorY);
  const int endRow = std::min(rg35xxsp::kSpGlyphRows, bottom - anchorY);
  for (; *text && x < clip_.x + clip_.w; ++text, x += 8) {
    const auto ch = static_cast<unsigned char>(*text);
    if (ch == ' ') continue;
    const int anchorX = sharpX(x);
    const auto* glyph = rg35xxsp::kSpGlyph[(ch >= 32 && ch <= 126) ? ch - 32 : '?' - 32];
    for (int row = firstRow; row < endRow; ++row) {
      auto* line = sharpPixels_.data() + (anchorY + row) * LGFX::sharpWidth;
      unsigned bits = glyph[row];
      while (bits) {
        const int col = anchorX + __builtin_ctz(bits);
        if (col >= left && col < right) line[col] = color;
        bits &= bits - 1;
      }
    }
  }
}

void LGFX_Sprite::drawString(const char* text, int x, int y) {
  if (!text || !font_) return;
  if (textSize_ == 1 && font_->width == 8 && font_->height == 16) {
    if (clip_.w <= 0 || clip_.h <= 0) return;
    const int top = std::max(0, clip_.y - y);
    const int bottom = std::min(16, clip_.y + clip_.h - y);
    if (top >= bottom) return;
    const int clipRight = clip_.x + clip_.w;
    const uint16_t color = SDL_SwapBE16(textColor_);
    if (!sharpPixels_.empty()) drawSharpString(text, x, y, color);
    if (!hdPixels_.empty()) drawHdString(text, x, y, textColor_);
    for (; *text && x < clipRight; ++text, x += 8) {
      const int left = std::max(0, clip_.x - x);
      const int right = std::min(8, clipRight - x);
      if (left >= right) continue;
      const unsigned char ch = static_cast<unsigned char>(*text);
      const uint8_t* glyph = font_->bitmap + 16 * ((ch >= 32 && ch <= 126) ? ch - 32 : '?' - 32);
      for (int row = top; row < bottom; ++row) {
        const int bits = glyph[row];
        uint16_t* dst = pixels_.data() + ((y + row) * width_ + x + left);
        for (int col = left; col < right; ++col)
          if (bits & (0x80 >> col)) dst[col - left] = color;
      }
    }
    return;
  }
  for (; *text; ++text, x += font_->width * textSize_) {
    const unsigned char ch = static_cast<unsigned char>(*text);
    const uint8_t* glyph = font_->bitmap + 16 * ((ch >= 32 && ch <= 126) ? ch - 32 : '?' - 32);
    for (int row = 0; row < font_->height; ++row) {
      const int bits = glyph[row * 16 / font_->height];
      for (int col = 0; col < font_->width; ++col) {
        if (bits & (0x80 >> (col * 8 / font_->width)))
          fillRect(x + col * textSize_, y + row * textSize_, textSize_, textSize_, textColor_);
      }
    }
  }
}
