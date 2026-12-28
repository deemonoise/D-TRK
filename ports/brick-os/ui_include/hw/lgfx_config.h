#pragma once
// Native Linux /dev/fb0 (1024x768 XRGB8888) display backend for D-TRK OS on TrimUI Brick.
#include <SDL.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace lgfx {
struct IFont {
  const uint8_t* bitmap;
  const uint8_t* info;
  int width, height, baseline;
};
using FixedBMPfont = IFont;
using swap565_t = uint16_t;
}  // namespace lgfx
namespace fonts {
extern const lgfx::IFont AsciiFont8x16;
extern const lgfx::IFont Font0;
}  // namespace fonts

class LGFX_Sprite;

// Direct pixel surface for D-TRK OS bottom bar & system overlay (1024x768 XRGB8888).
struct FbCanvas {
  uint32_t* pixels = nullptr;
  int width = 1024;
  int height = 768;
  int stride = 1024;  // pixels per row

  static uint32_t from565(uint16_t c);
  static uint32_t blendColor(uint32_t bg, uint32_t fg, int alpha255);
  void fillRect(int x, int y, int w, int h, uint32_t rgb);
  void fillRoundedRect(int x, int y, int w, int h, int rad, uint32_t rgb);
  void drawRect(int x, int y, int w, int h, uint32_t rgb);
  void drawRoundedBorder(int x, int y, int w, int h, int rad, uint32_t rgb, int thickness = 1);
  void drawTextHd(const char* text, int x, int y, bool bold, uint32_t rgb);
  void drawCenteredHd(const char* text, int x, int y, int w, int h, bool bold, uint32_t rgb);
  // Exact same 16x32 anti-aliased tracker font (brick::kHdFont) used throughout D-TRK.
  void drawTextTracker(const char* text, int x, int y, uint32_t rgb);
  void drawCenteredTracker(const char* text, int x, int y, int w, int h, uint32_t rgb);
  static int measureTrackerWidth(const char* text);
};

class LGFX {
 public:
  bool begin(bool fullscreen = true, bool headless = false, bool deckCanvas = false);
  ~LGFX();

  std::function<void(LGFX_Sprite&)> overlay;
  std::function<void(FbCanvas&)> osChrome;   // Bottom status bar + OS system menu overlay
  bool getTouch(int32_t* x, int32_t* y);
  void touch(int x, int y, bool pressed);
  void present(const uint16_t* frame, const uint16_t* sharp = nullptr, const uint16_t* hd = nullptr);
  void presentOsOnly();      // Refresh full screen (e.g. while USB Drive modal is active)
  void presentChromeFast();  // Fast 30 FPS bottom visualizer update without re-blitting 960x640 tracker
  void drawBootSplash(const char* title, const char* subtitle, int progressPct = -1);
  void startWrite() {}
  void endWrite() { present(lines_.data()); }
  void pushImageDMA(int x, int y, int width, int height, const lgfx::swap565_t* data);
  void invertDisplay(bool on) { inverted_ = on; }
  void writeCommand(int command) { idleColor_ = command == 0x39; }

  static constexpr int width = 480, height = 320;
  static constexpr int hdWidth = 960, hdHeight = 640;
  static constexpr int fbWidth = 1024, fbHeight = 768;
  static constexpr int trackerX = (fbWidth - hdWidth) / 2;  // 32
  static constexpr int trackerY = 12;                       // Tracker y: 12..652, Bottom view y: 662..756

  bool sharpText() const { return false; }
  bool hdText() const { return true; }
  bool deckCanvas() const { return false; }
  bool deckPanels() const { return false; }

 private:
  void blitToFb();
  int fbFd_ = -1;
  uint32_t* fbMem_ = nullptr;
  size_t fbMapSize_ = 0;
  int fbW_ = fbWidth, fbH_ = fbHeight, fbStride_ = fbWidth;
  int fbYresVirt_ = fbHeight, fbPage_ = 0;
  std::vector<uint32_t> backBuf_;
  std::unique_ptr<LGFX_Sprite> composite_;
  std::vector<uint16_t> lines_;
  std::vector<uint16_t> lastHd_;
  bool inverted_ = false, idleColor_ = false, pressed_ = false;
  int touchX_ = 0, touchY_ = 0;
};

class LGFX_Sprite {
 public:
  explicit LGFX_Sprite(LGFX* display) : display_(display) {}
  void setPsram(bool) {}
  void setColorDepth(int) {}
  void* createSprite(int w, int h);
  void* getBuffer() { return pixels_.data(); }
  void pushSprite(int, int) {
    display_->present(pixels_.data(), nullptr, hdPixels_.empty() ? nullptr : hdPixels_.data());
  }
  void fillScreen(uint16_t color) { fillRect(0, 0, width_, height_, color); }
  void setClipRect(int x, int y, int w, int h);
  void clearClipRect() { clip_ = {0, 0, width_, height_}; }
  void fillRect(int x, int y, int w, int h, uint16_t color);
  void drawFastHLine(int x, int y, int w, uint16_t c) { fillRect(x, y, w, 1, c); }
  void drawFastVLine(int x, int y, int h, uint16_t c) { fillRect(x, y, 1, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t color);
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t color);
  void drawLine(int x, int y, int x2, int y2, uint16_t color);
  void fillTriangle(int x, int y, int x2, int y2, int x3, int y3, uint16_t color);
  void fillCircle(int x, int y, int r, uint16_t color);
  void setTextColor(uint16_t color) { textColor_ = color; }
  void setTextSize(int size) { textSize_ = size; }
  void setFont(const lgfx::IFont* font) { font_ = font; }
  void drawString(const char* text, int x, int y);

 private:
  friend class LGFX;
  void drawHdString(const char* text, int x, int y, uint16_t color);
  void drawHdLine(int x, int y, int x2, int y2, uint16_t color);
  void drawHdCircle(int x, int y, int r, uint16_t color);
  void blendHdPixel(int px, int py, uint16_t color, int alpha15);
  LGFX* display_;
  std::vector<uint16_t> pixels_, hdPixels_;
  int width_ = 0, height_ = 0, textSize_ = 1;
  bool suppressHd_ = false;
  uint16_t textColor_ = 0xffff;
  const lgfx::IFont* font_ = &fonts::AsciiFont8x16;
  SDL_Rect clip_{};
};
