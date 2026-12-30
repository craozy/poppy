// Joins the drawing with the board: everything also stays in memory, so screens can be revealed little by little.
#pragma once
#include "renderer.h"
#include "esphome/components/display/display.h"
#include "esphome/components/font/font.h"
#include "esphome/core/helpers.h"

namespace face {

class BoardCanvas : public esphome::display::Display {
 public:
  esphome::display::Display *real = nullptr;
  esphome::font::Font *fonts[7]{};

  bool prepare() {
    if (frame_ == nullptr) {
      esphome::RAMAllocator<uint16_t> a;
      frame_ = a.allocate(360 * 360);
      if (frame_ != nullptr) std::fill_n(frame_, 360 * 360, 0);
    }
    return frame_ != nullptr;
  }
  void direct(bool d) { direct_ = d; }
  void pixel(int x, int y, Rgb k) {
    if (x < 0 || y < 0 || x > 359 || y > 359) return;
    frame_[y * 360 + x] = (k.r & 0xF8) << 8 | (k.g & 0xFC) << 3 | k.b >> 3;
    if (direct_) real->draw_pixel_at(x, y, esphome::Color(k.r, k.g, k.b));
  }
  void row(int a, int b, int y, Rgb k) {
    a = std::max(a, 0);
    b = std::min(b, 360);
    if (a >= b) return;
    std::fill(frame_ + y * 360 + a, frame_ + y * 360 + b, (uint16_t) ((k.r & 0xF8) << 8 | (k.g & 0xFC) << 3 | k.b >> 3));
    if (direct_) for (int x = a; x < b; x++) real->draw_pixel_at(x, y, esphome::Color(k.r, k.g, k.b));
  }
  void flush(int x, int y) {
    const uint16_t c = frame_[y * 360 + x];
    real->draw_pixel_at(x, y, esphome::Color((c >> 8) & 0xF8, (c >> 3) & 0xFC, (c << 3) & 0xF8));
  }
  void text(int x, int y, Font f, Rgb k, Rgb background, const char *s) {
    this->print(x, y, fonts[f], esphome::Color(k.r, k.g, k.b), esphome::display::TextAlign::CENTER, s, esphome::Color(background.r, background.g, background.b));
  }
  int width(Font f, const char *s) {
    int w, x, b, h;
    fonts[f]->measure(s, &w, &x, &b, &h);
    return w;
  }
  // What ESPHome uses to write text here.
  void draw_pixel_at(int x, int y, esphome::Color c) override { this->pixel(x, y, {c.r, c.g, c.b}); }
  esphome::display::DisplayType get_display_type() override { return esphome::display::DisplayType::DISPLAY_TYPE_COLOR; }
  void update() override {}

 protected:
  int get_width_internal() override { return 360; }
  int get_height_internal() override { return 360; }
  uint16_t *frame_ = nullptr;
  bool direct_ = true;
};
inline BoardCanvas *canvas = nullptr;

}  // namespace face
