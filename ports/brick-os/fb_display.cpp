#include "hw/lgfx_config.h"
#include "hd_font.h"
#include "ui/opal_font.h"
#include "ui/theme.h"

#include <fcntl.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace fonts {
const lgfx::IFont AsciiFont8x16 = ui::kOpalFont;
const lgfx::IFont Font0{ui::kOpalFontBitmap, ui::kOpalFontInfo, 6, 8, 7};
}  // namespace fonts

namespace {
inline uint16_t blend565(uint16_t bg, uint16_t fg, int a) {
  if (a >= 15) return fg;
  if (a <= 0) return bg;
  const int ia = 15 - a;
  const int r = (((fg >> 11) & 0x1F) * a + ((bg >> 11) & 0x1F) * ia + 7) / 15;
  const int g = (((fg >> 5) & 0x3F) * a + ((bg >> 5) & 0x3F) * ia + 7) / 15;
  const int b = ((fg & 0x1F) * a + (bg & 0x1F) * ia + 7) / 15;
  return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

inline uint32_t rgb565ToXrgb8888(uint16_t c) {
  const uint32_t r = ((c >> 11) & 0x1Fu) * 255u / 31u;
  const uint32_t g = ((c >> 5) & 0x3Fu) * 255u / 63u;
  const uint32_t b = (c & 0x1Fu) * 255u / 31u;
  return 0xFF000000u | (r << 16) | (g << 8) | b;
}

inline uint32_t blendXrgb(uint32_t bg, uint32_t fg, int a15) {
  if (a15 >= 15) return fg;
  if (a15 <= 0) return bg;
  const int ia = 15 - a15;
  const uint32_t r = ((((fg >> 16) & 0xFF) * a15 + ((bg >> 16) & 0xFF) * ia + 7) / 15) & 0xFFu;
  const uint32_t g = ((((fg >> 8) & 0xFF) * a15 + ((bg >> 8) & 0xFF) * ia + 7) / 15) & 0xFFu;
  const uint32_t b = (((fg & 0xFF) * a15 + (bg & 0xFF) * ia + 7) / 15) & 0xFFu;
  return 0xFF000000u | (r << 16) | (g << 8) | b;
}

// Fast 64K lookup table for RGB565 -> XRGB8888 blit (960x640 takes <0.3 ms on Cortex-A53).
const uint32_t* rgb565Lut() {
  static uint32_t lut[65536];
  static bool ready = [] {
    for (int i = 0; i < 65536; ++i) lut[i] = rgb565ToXrgb8888(static_cast<uint16_t>(i));
    return true;
  }();
  (void)ready;
  return lut;
}
}  // namespace

uint32_t FbCanvas::from565(uint16_t c) { return rgb565ToXrgb8888(c); }

uint32_t FbCanvas::blendColor(uint32_t bg, uint32_t fg, int alpha255) {
  if (alpha255 <= 0) return bg | 0xFF000000u;
  if (alpha255 >= 255) return fg | 0xFF000000u;
  const int ia = 255 - alpha255;
  const uint32_t r = ((((fg >> 16) & 0xFFu) * alpha255 + ((bg >> 16) & 0xFFu) * ia + 127) / 255) & 0xFFu;
  const uint32_t g = ((((fg >> 8) & 0xFFu) * alpha255 + ((bg >> 8) & 0xFFu) * ia + 127) / 255) & 0xFFu;
  const uint32_t b = (((fg & 0xFFu) * alpha255 + (bg & 0xFFu) * ia + 127) / 255) & 0xFFu;
  return 0xFF000000u | (r << 16) | (g << 8) | b;
}

void FbCanvas::fillRect(int x, int y, int w, int h, uint32_t rgb) {
  if (!pixels || w <= 0 || h <= 0) return;
  const int x0 = std::max(0, x);
  const int y0 = std::max(0, y);
  const int x1 = std::min(width, x + w);
  const int y1 = std::min(height, y + h);
  if (x1 <= x0 || y1 <= y0) return;
  const uint32_t px = rgb | 0xFF000000u;
  for (int row = y0; row < y1; ++row) {
    std::fill_n(pixels + row * stride + x0, x1 - x0, px);
  }
}

void FbCanvas::drawRect(int x, int y, int w, int h, uint32_t rgb) {
  fillRect(x, y, w, 1, rgb);
  fillRect(x, y + h - 1, w, 1, rgb);
  fillRect(x, y, 1, h, rgb);
  fillRect(x + w - 1, y, 1, h, rgb);
}

void FbCanvas::fillRoundedRect(int x, int y, int w, int h, int rad, uint32_t rgb) {
  if (!pixels || w <= 0 || h <= 0) return;
  rad = std::clamp(rad, 0, std::min(w, h) / 2);
  if (rad <= 0) {
    fillRect(x, y, w, h, rgb);
    return;
  }
  fillRect(x, y + rad, w, h - 2 * rad, rgb);
  const float fr = static_cast<float>(rad);
  for (int dy = 0; dy < rad; ++dy) {
    const float yDist = fr - static_cast<float>(dy) - 0.5f;
    const float xSpan = std::sqrt(std::max(0.f, fr * fr - yDist * yDist));
    const int inset = static_cast<int>(std::floor(fr - xSpan));
    const int x0 = x + inset;
    const int span = w - 2 * inset;
    fillRect(x0, y + dy, span, 1, rgb);
    fillRect(x0, y + h - 1 - dy, span, 1, rgb);
  }
}

void FbCanvas::drawRoundedBorder(int x, int y, int w, int h, int rad, uint32_t rgb, int thickness) {
  if (!pixels || w <= 2 || h <= 2) return;
  for (int t = 0; t < thickness; ++t) {
    const int rx = x + t, ry = y + t, rw = w - 2 * t, rh = h - 2 * t;
    const int r = std::clamp(rad - t, 0, std::min(rw, rh) / 2);
    if (rw <= 0 || rh <= 0) break;
    fillRect(rx + r, ry, rw - 2 * r, 1, rgb);
    fillRect(rx + r, ry + rh - 1, rw - 2 * r, 1, rgb);
    fillRect(rx, ry + r, 1, rh - 2 * r, rgb);
    fillRect(rx + rw - 1, ry + r, 1, rh - 2 * r, rgb);
    if (r > 0) {
      const uint32_t px = rgb | 0xFF000000u;
      auto plot = [&](int pxX, int pxY, int a15) {
        if (pxX < 0 || pxX >= width || pxY < 0 || pxY >= height) return;
        pixels[pxY * stride + pxX] = blendXrgb(pixels[pxY * stride + pxX], px, a15);
      };
      const float fr = static_cast<float>(r);
      for (int dy = 0; dy <= r; ++dy) {
        for (int dx = 0; dx <= r; ++dx) {
          const float diff = std::fabs(std::sqrt(static_cast<float>(dx * dx + dy * dy)) - fr);
          if (diff < 1.f) {
            const int a = std::clamp(static_cast<int>(std::lround((1.f - diff) * 15.f)), 0, 15);
            plot(rx + r - dx, ry + r - dy, a);
            plot(rx + rw - 1 - r + dx, ry + r - dy, a);
            plot(rx + r - dx, ry + rh - 1 - r + dy, a);
            plot(rx + rw - 1 - r + dx, ry + rh - 1 - r + dy, a);
          }
        }
      }
    }
  }
}

void FbCanvas::drawTextHd(const char* text, int x, int y, bool bold, uint32_t rgb) {
  if (!pixels || !text || !*text) return;
  const int cw = bold ? brick::kHdBoldW : brick::kHdSmallW;
  const int ch = bold ? brick::kHdBoldH : brick::kHdSmallH;
  const int glyphStride = bold ? brick::kHdBoldStride : brick::kHdSmallStride;
  const int adv = bold ? 14 : 9;
  const uint32_t fg = rgb | 0xFF000000u;
  for (; *text && x < width; ++text, x += adv) {
    const unsigned char c = static_cast<unsigned char>(*text);
    if (c == ' ') continue;
    const int idx = (c >= 32 && c <= 126) ? c - 32 : '?' - 32;
    const uint8_t* glyph = bold ? brick::kHdBold[idx] : brick::kHdSmall[idx];
    const int r0 = std::max(0, -y);
    const int r1 = std::min(ch, height - y);
    const int c0 = std::max(0, -x);
    const int c1 = std::min(cw, width - x);
    for (int row = r0; row < r1; ++row) {
      const uint8_t* srcRow = glyph + row * glyphStride;
      uint32_t* dstRow = pixels + (y + row) * stride + x;
      for (int col = c0; col < c1; ++col) {
        const uint8_t pair = srcRow[col >> 1];
        const int a = (col & 1) ? (pair & 0x0F) : (pair >> 4);
        if (a) dstRow[col] = blendXrgb(dstRow[col], fg, a);
      }
    }
  }
}

void FbCanvas::drawCenteredHd(const char* text, int x, int y, int w, int h, bool bold, uint32_t rgb) {
  if (!text || !*text) return;
  const int len = static_cast<int>(std::strlen(text));
  const int cw = bold ? brick::kHdBoldW : brick::kHdSmallW;
  const int ch = bold ? brick::kHdBoldH : brick::kHdSmallH;
  const int adv = bold ? 14 : 9;
  const int tw = len > 0 ? (len - 1) * adv + cw : 0;
  drawTextHd(text, x + (w - tw) / 2, y + (h - ch) / 2, bold, rgb);
}

int FbCanvas::measureTrackerWidth(const char* text) {
  if (!text || !*text) return 0;
  return static_cast<int>(std::strlen(text)) * brick::kHdFontW;
}

void FbCanvas::drawTextTracker(const char* text, int x, int y, uint32_t rgb) {
  if (!pixels || !text || !*text) return;
  const uint32_t fg = rgb | 0xFF000000u;
  for (; *text && x < width; ++text, x += brick::kHdFontW) {
    const unsigned char c = static_cast<unsigned char>(*text);
    if (c == ' ') continue;
    const uint8_t* glyph = brick::kHdFont[(c >= 32 && c <= 126) ? c - 32 : '?' - 32];
    const int r0 = std::max(0, -y);
    const int r1 = std::min(brick::kHdFontH, height - y);
    const int c0 = std::max(0, -x);
    const int c1 = std::min(brick::kHdFontW, width - x);
    for (int row = r0; row < r1; ++row) {
      const uint8_t* srcRow = glyph + row * brick::kHdFontStride;
      uint32_t* dstRow = pixels + (y + row) * stride + x;
      for (int col = c0; col < c1; ++col) {
        const uint8_t pair = srcRow[col >> 1];
        const int a = (col & 1) ? (pair & 0x0F) : (pair >> 4);
        if (a) dstRow[col] = blendXrgb(dstRow[col], fg, a);
      }
    }
  }
}

void FbCanvas::drawCenteredTracker(const char* text, int x, int y, int w, int h, uint32_t rgb) {
  if (!text || !*text) return;
  const int tw = measureTrackerWidth(text);
  drawTextTracker(text, x + (w - tw) / 2, y + (h - brick::kHdFontH) / 2, rgb);
}

bool LGFX::begin(bool, bool headless, bool) {
  lines_.resize(width * height);
  lastHd_.assign(hdWidth * hdHeight, 0);
  if (!headless) {
    fbFd_ = open("/dev/fb0", O_RDWR);
    if (fbFd_ < 0) {
      SDL_Log("fb_display: failed to open /dev/fb0");
      return false;
    }
    struct fb_var_screeninfo vinfo{};
    struct fb_fix_screeninfo finfo{};
    if (ioctl(fbFd_, FBIOGET_VSCREENINFO, &vinfo) != 0 || ioctl(fbFd_, FBIOGET_FSCREENINFO, &finfo) != 0) {
      SDL_Log("fb_display: FBIOGET_*SCREENINFO failed");
      close(fbFd_);
      fbFd_ = -1;
      return false;
    }
    fbW_ = static_cast<int>(vinfo.xres);
    fbH_ = static_cast<int>(vinfo.yres);
    fbStride_ = static_cast<int>(finfo.line_length / 4);
    fbYresVirt_ = static_cast<int>(vinfo.yres_virtual);
    fbPage_ = 0;
    fbMapSize_ = finfo.smem_len;
    void* mem = mmap(nullptr, fbMapSize_, PROT_READ | PROT_WRITE, MAP_SHARED, fbFd_, 0);
    if (mem == MAP_FAILED) {
      SDL_Log("fb_display: mmap failed");
      close(fbFd_);
      fbFd_ = -1;
      return false;
    }
    fbMem_ = static_cast<uint32_t*>(mem);
    // Unblank and unconditionally pan /dev/fb0 so Allwinner sunxi-disp2 switches off U-Boot's bootlogo.
    ioctl(fbFd_, FBIOBLANK, FB_BLANK_UNBLANK);
    vinfo.xoffset = 0;
    vinfo.yoffset = 0;
    vinfo.activate = FB_ACTIVATE_NOW | FB_ACTIVATE_FORCE;
    ioctl(fbFd_, FBIOPAN_DISPLAY, &vinfo);
    // Prepare software backbuffer without flashing an empty black frame yet; caller draws splash or first frame.
    backBuf_.assign(static_cast<size_t>(fbW_) * fbH_, rgb565ToXrgb8888(ui::kBg));
    SDL_Log("fb_display: /dev/fb0 ready (%dx%d, yvirt=%d, stride=%d, bpp=%u)",
            fbW_, fbH_, fbYresVirt_, fbStride_, vinfo.bits_per_pixel);
  }
  composite_ = std::make_unique<LGFX_Sprite>(this);
  composite_->createSprite(width, height);
  return true;
}

LGFX::~LGFX() {
  if (fbMem_ && fbMem_ != MAP_FAILED) munmap(fbMem_, fbMapSize_);
  if (fbFd_ >= 0) close(fbFd_);
}

bool LGFX::getTouch(int32_t* x, int32_t* y) {
  *x = touchX_;
  *y = touchY_;
  return pressed_;
}

void LGFX::touch(int x, int y, bool pressed) {
  touchX_ = x;
  touchY_ = y;
  pressed_ = pressed;
}

void LGFX::blitToFb() {
  if (!fbMem_ || backBuf_.empty()) return;
  const bool dbl = (fbYresVirt_ >= fbH_ * 2) &&
                   (static_cast<size_t>(fbH_ * 2) * static_cast<size_t>(fbStride_) * sizeof(uint32_t) <= fbMapSize_);
  const int nextPage = dbl ? (1 - fbPage_) : 0;
  const int yOff = nextPage * fbH_;
  const int copyW = std::min(fbW_, fbStride_);
  const size_t rowBytes = static_cast<size_t>(copyW) * sizeof(uint32_t);
  for (int y = 0; y < fbH_; ++y) {
    std::memcpy(fbMem_ + (yOff + y) * fbStride_, backBuf_.data() + y * fbW_, rowBytes);
  }
  struct fb_var_screeninfo vinfo{};
  if (ioctl(fbFd_, FBIOGET_VSCREENINFO, &vinfo) == 0) {
    vinfo.xoffset = 0;
    vinfo.yoffset = static_cast<uint32_t>(yOff);
    vinfo.activate = FB_ACTIVATE_NOW;
    ioctl(fbFd_, FBIOPAN_DISPLAY, &vinfo);
  }
  fbPage_ = nextPage;
}

void LGFX::drawBootSplash(const char* title, const char* subtitle, int progressPct) {
  if (!fbMem_ || backBuf_.empty()) return;
  const uint32_t bg = 0x080C12u;
  const uint32_t grid = 0x0E1520u;
  const uint32_t card = 0x101824u;
  const uint32_t cyan = 0x00B4E6u;
  const uint32_t orange = 0xFF8800u;
  const uint32_t text = 0xEAF4FFu;
  const uint32_t dim = 0x7A9BB8u;

  std::fill(backBuf_.begin(), backBuf_.end(), bg | 0xFF000000u);
  FbCanvas fb{backBuf_.data(), fbW_, fbH_, fbW_};

  for (int x = 32; x < fbW_ - 32; x += 32) fb.fillRect(x, 48, 1, fbH_ - 96, grid);
  for (int y = 48; y < fbH_ - 48; y += 32) fb.fillRect(32, y, fbW_ - 64, 1, grid);

  const int cw = 760, ch = 250;
  const int cx = (fbW_ - cw) / 2, cy = (fbH_ - ch) / 2;
  fb.fillRoundedRect(cx, cy, cw, ch, 14, card);
  fb.drawRoundedBorder(cx, cy, cw, ch, 14, cyan, 2);
  fb.fillRect(cx + 36, cy + 20, cw - 72, 3, cyan);
  fb.fillRect(cx + 36, cy + ch - 23, cw - 72, 3, orange);

  if (title && *title) fb.drawCenteredTracker(title, cx, cy + 44, cw, 40, text);
  if (subtitle && *subtitle) fb.drawCenteredTracker(subtitle, cx, cy + 104, cw, 36, dim);

  if (progressPct >= 0) {
    const int bw = cw - 120, bh = 20;
    const int bx = cx + 60, by = cy + 168;
    fb.fillRoundedRect(bx, by, bw, bh, 6, bg);
    fb.drawRoundedBorder(bx, by, bw, bh, 6, dim, 1);
    const int pct = std::clamp(progressPct, 0, 100);
    const int fw = ((bw - 4) * pct) / 100;
    if (fw > 2) fb.fillRoundedRect(bx + 2, by + 2, fw, bh - 4, 4, cyan);
  }
  blitToFb();
}

void LGFX::presentOsOnly() {
  if (!fbMem_ || backBuf_.empty()) return;
  const uint32_t bg = rgb565ToXrgb8888(ui::kBg);
  std::fill(backBuf_.begin(), backBuf_.end(), bg);
  // Keep last tracker HD frame underneath OS modal for visual continuity.
  if (lastHd_.size() == static_cast<size_t>(hdWidth * hdHeight)) {
    const uint32_t* lut = rgb565Lut();
    const int x0 = std::max(0, (fbW_ - hdWidth) / 2);
    const int y0 = trackerY;
    for (int y = 0; y < hdHeight && y0 + y < fbH_; ++y) {
      const uint16_t* src = lastHd_.data() + y * hdWidth;
      uint32_t* dst = backBuf_.data() + (y0 + y) * fbW_ + x0;
      for (int x = 0; x < hdWidth && x0 + x < fbW_; ++x) dst[x] = lut[src[x]];
    }
  }
  if (osChrome) {
    FbCanvas canvas{backBuf_.data(), fbW_, fbH_, fbW_};
    osChrome(canvas);
  }
  blitToFb();
}

void LGFX::presentChromeFast() {
  if (!fbMem_ || backBuf_.empty() || !osChrome) return;
  const uint32_t bg = rgb565ToXrgb8888(ui::kBg);
  // Clear only the area below the 960x640 tracker canvas and redraw the bottom visualizer.
  const int yStart = std::min(fbH_, trackerY + hdHeight);
  if (yStart < fbH_) {
    std::fill(backBuf_.begin() + static_cast<size_t>(yStart) * fbW_, backBuf_.end(), bg);
  }
  FbCanvas canvas{backBuf_.data(), fbW_, fbH_, fbW_};
  osChrome(canvas);
  blitToFb();
}

void LGFX::present(const uint16_t* frame, const uint16_t*, const uint16_t* hd) {
  if (!frame || !fbMem_ || backBuf_.empty()) return;
  if (overlay) {
    auto* composite = static_cast<uint16_t*>(composite_->getBuffer());
    std::copy_n(frame, width * height, composite);
    if (hd && !composite_->hdPixels_.empty())
      std::copy_n(hd, hdWidth * hdHeight, composite_->hdPixels_.data());
    overlay(*composite_);
    frame = composite;
    if (hd && !composite_->hdPixels_.empty()) hd = composite_->hdPixels_.data();
  }

  const uint32_t bg = rgb565ToXrgb8888(ui::kBg);
  std::fill(backBuf_.begin(), backBuf_.end(), bg);

  const uint32_t* lut = rgb565Lut();
  const int x0 = std::max(0, (fbW_ - hdWidth) / 2);
  const int y0 = trackerY;

  if (hd) {
    const int total = hdWidth * hdHeight;
    if (!inverted_ && !idleColor_) {
      std::copy_n(hd, total, lastHd_.data());
      for (int y = 0; y < hdHeight && y0 + y < fbH_; ++y) {
        const uint16_t* src = hd + y * hdWidth;
        uint32_t* dst = backBuf_.data() + (y0 + y) * fbW_ + x0;
        for (int x = 0; x < hdWidth && x0 + x < fbW_; ++x) dst[x] = lut[src[x]];
      }
    } else {
      for (int y = 0; y < hdHeight && y0 + y < fbH_; ++y) {
        const uint16_t* src = hd + y * hdWidth;
        uint16_t* save = lastHd_.data() + y * hdWidth;
        uint32_t* dst = backBuf_.data() + (y0 + y) * fbW_ + x0;
        for (int x = 0; x < hdWidth && x0 + x < fbW_; ++x) {
          uint16_t v = src[x];
          if (idleColor_)
            v = ((v & 0x8000) ? 0xf800 : 0) | ((v & 0x0400) ? 0x07e0 : 0) | ((v & 0x0010) ? 0x001f : 0);
          if (inverted_) v = static_cast<uint16_t>(~v);
          save[x] = v;
          dst[x] = lut[v];
        }
      }
    }
  } else {
    // 2x integer upscale fallback for PERF raw-buffer transforms (480x320 -> 960x640).
    for (int y = 0; y < height; ++y) {
      const uint16_t* src = frame + y * width;
      uint32_t* dst0 = backBuf_.data() + (y0 + y * 2) * fbW_ + x0;
      uint32_t* dst1 = backBuf_.data() + (y0 + y * 2 + 1) * fbW_ + x0;
      uint16_t* save0 = lastHd_.data() + (y * 2) * hdWidth;
      uint16_t* save1 = lastHd_.data() + (y * 2 + 1) * hdWidth;
      for (int x = 0; x < width; ++x) {
        uint16_t v = SDL_SwapBE16(src[x]);
        if (idleColor_)
          v = ((v & 0x8000) ? 0xf800 : 0) | ((v & 0x0400) ? 0x07e0 : 0) | ((v & 0x0010) ? 0x001f : 0);
        if (inverted_) v = static_cast<uint16_t>(~v);
        const uint32_t px = lut[v];
        dst0[x * 2] = dst0[x * 2 + 1] = dst1[x * 2] = dst1[x * 2 + 1] = px;
        save0[x * 2] = save0[x * 2 + 1] = save1[x * 2] = save1[x * 2 + 1] = v;
      }
    }
  }

  if (osChrome) {
    FbCanvas canvas{backBuf_.data(), fbW_, fbH_, fbW_};
    osChrome(canvas);
  }
  blitToFb();
}

void LGFX::pushImageDMA(int x, int y, int w, int h, const lgfx::swap565_t* data) {
  if (x < 0 || y < 0 || w < 0 || h < 0 || x + w > width || y + h > height) return;
  for (int row = 0; row < h; ++row) std::copy_n(data + row * w, w, lines_.data() + (row + y) * width + x);
}

// --- LGFX_Sprite (with 2x 960x640 HD rendering) ---
void* LGFX_Sprite::createSprite(int w, int h) {
  width_ = w;
  height_ = h;
  pixels_.resize(w * h);
  if (w == LGFX::width && h == LGFX::height)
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
  const float dx = fx1 - fx0, dy = fy1 - fy0;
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
    if (f < 0.5f) plot(x, iy - 1, (0.5f - f) * 0.5f);
    else plot(x, iy + 2, (f - 0.5f) * 0.5f);
    intery += grad;
  }
}

void LGFX_Sprite::drawHdCircle(int cx, int cy, int r, uint16_t color) {
  const float fcx = cx * 2.f + 0.5f, fcy = cy * 2.f + 0.5f, fr = r * 2.f + 0.5f;
  const int x0 = static_cast<int>(std::floor(fcx - fr - 1.f));
  const int x1 = static_cast<int>(std::ceil(fcx + fr + 1.f));
  const int y0 = static_cast<int>(std::floor(fcy - fr - 1.f));
  const int y1 = static_cast<int>(std::ceil(fcy + fr + 1.f));
  for (int py = y0; py <= y1; ++py) {
    const float dy = static_cast<float>(py) - fcy;
    for (int px = x0; px <= x1; ++px) {
      const float dx = static_cast<float>(px) - fcx;
      const float cov = std::clamp(fr + 0.5f - std::sqrt(dx * dx + dy * dy), 0.f, 1.f);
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

void LGFX_Sprite::drawString(const char* text, int x, int y) {
  if (!text || !font_) return;
  if (textSize_ == 1 && font_->width == 8 && font_->height == 16) {
    if (clip_.w <= 0 || clip_.h <= 0) return;
    const int top = std::max(0, clip_.y - y);
    const int bottom = std::min(16, clip_.y + clip_.h - y);
    if (top >= bottom) return;
    const int clipRight = clip_.x + clip_.w;
    const uint16_t color = SDL_SwapBE16(textColor_);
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
