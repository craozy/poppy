// Paints the view: compares with what is already drawn, touches only the difference, and animates screen changes.
#pragma once
#include "panel.h"

namespace face {

// ESPHome 2026.12.3 draws areas narrower than the screen wrongly on this panel: each row gets an extra
// header that shows up as dots and shifts the image. Avoided by always touching both edges of what changed.
template<class L> struct FullRows {
  L &l;
  int y0 = 999, y1 = -1;
  void pixel(int x, int y, Rgb k) { y0 = std::min(y0, y); y1 = std::max(y1, y); l.pixel(x, y, k); }
  void flush_pixel(L &o, int x, int y) { y0 = std::min(y0, y); y1 = std::max(y1, y); o.flush(x, y); }
  void text(int x, int y, Font f, Rgb k, Rgb background, const char *s) { l.text(x, y, f, k, background, s); }
  int width(Font f, const char *s) { return l.width(f, s); }
  void row(int a, int b, int y, Rgb k) { y0 = std::min(y0, y); y1 = std::max(y1, y); l.row(a, b, y, k); }
  void close() {
    if (y1 < 0) return;
    // The row farthest from the centre; and if the edge would still be visible, one beyond it.
    int y = C - y0 > y1 - C ? y0 : y1;
    if (std::abs(y - C) < 24) y = C - 24;
    l.pixel(0, y, BLACK);
    l.pixel(359, y, BLACK);
  }
};
// How a new screen appears: a circle that opens or closes at a point, or a curtain.
class Renderer {
 public:
  static constexpr uint32_t DURATION = 280;
  // The canvas keeps everything in memory; "direct" decides whether it also goes to the screen, and "flush" copies one pixel.
  template<class L> void draw(L &l, View &v) {
    FullRows<L> r{l};
    const bool fresh = !ready_ || v.page != shown_page_ || (v.page == P_FACE && v.face != face_) ||
                       (v.page == P_DETAIL && v.which != which_) || (v.page == P_PICKER && v.list != shown_list_);
    if (fresh) {
      const bool animate = ready_ && v.transition.kind != STILL && v.page != shown_page_;
      transition_ = animate ? v.transition : Transition{};
      v.transition = {};
      if (v.page == P_DETAIL && shown_page_ == P_BUTTONS) arc_ = 0;  // fills up when opening
      if (animate) l.direct(false);
      paint(r, v, true);
      l.direct(true);
      since_ = 0; done_ = 0; frames = 0;
      if (animate) { r.y1 = -1; r.y0 = 999; }
    } else if (transition_.kind != STILL) advance(r, l, v.now);
    else paint(r, v, false);
    r.close();
  }
  int frames = 0;  // of the last transition, for measuring
  bool animating() const { return transition_.kind != STILL || arc_moving_; }

 private:
  template<class R, class L> void advance(R &r, L &l, uint32_t now) {
    if (since_ == 0) since_ = now;  // from when it starts to show, not from when it was prepared
    frames++;
    const float t = std::min(1.f, (now - since_) / (float) DURATION), k = t * t * (3 - 2 * t);
    const bool curtain = transition_.kind == FROM_RIGHT || transition_.kind == FROM_LEFT;
    const int total = curtain ? 360 : (int) length(transition_.x - C, transition_.y - C) + 256, h = t >= 1 ? total : (int) (total * k);
    if (curtain) {
      for (int y = 0; y < 360; y++) for (int i = done_; i < h; i++) r.flush_pixel(l, transition_.kind == FROM_RIGHT ? 359 - i : i, y);
    } else {
      // What gets revealed is always a ring: it grows when opening and shrinks when closing.
      const int a = transition_.kind == OPEN ? done_ : total - h, b = transition_.kind == OPEN ? h : total - done_;
      for (int y = 0; y < 360; y++) {
        const int d = y - transition_.y;
        if (std::abs(d) >= b) continue;
        const int hb = (int) std::ceil(std::sqrt((float) (b * b - d * d))), ha = std::abs(d) < a ? (int) std::ceil(std::sqrt((float) (a * a - d * d))) : 0;
        for (int x = std::max(0, transition_.x - hb); x < std::min(360, transition_.x - ha); x++) r.flush_pixel(l, x, y);
        for (int x = std::max(0, transition_.x + ha); x < std::min(360, transition_.x + hb); x++) r.flush_pixel(l, x, y);
      }
    }
    done_ = h;
    if (t >= 1) transition_ = {};
  }
  template<class L> void paint(L &l, const View &v, bool full) {
    if (full) for (int y = 0; y < 360; y++) l.row(0, 360, y, BLACK);
    if (v.page == P_BUTTONS) {
      for (int i = 0; i < 4; i++) {
        Rgb f, t;
        button_colors(v.button[i], i, f, t);
        const std::string signature = v.button[i].caption() + (char) f.r + (char) f.g + (char) f.b;
        if (full || signature != signatures_[i]) draw_button(l, i, v.button[i]);
        signatures_[i] = signature;
      }
      if (full) draw_small_face(l);
    } else if (v.page != P_FACE) {
      auto e = v.build();
      for (size_t i = 0; i < e.size(); i++) if (full || i >= elems_.size() || !(e[i] == elems_[i])) draw_elem(l, e[i]);
      elems_ = std::move(e);
      if (v.page == P_DETAIL) {
        const Arc a = v.arc();
        const float d = a.value - arc_, n = std::fabs(d) < 0.006f ? a.value : arc_ + (d > 0 ? 1 : -1) * std::max(0.006f, std::fabs(d) * 0.22f);
        const float shown = full ? arc_ : n;
        if (full || shown != arc_ || !(a.color == arc_color_)) draw_arc(l, shown, a.color, full ? nullptr : &arc_, arc_color_);
        arc_ = shown; arc_color_ = a.color; arc_moving_ = arc_ != a.value;
      }
    } else {
      const Scene e = scene(v.face, v.t);
      draw_scene(l, e, previous_, full);
      previous_ = e;
      if (full || v.text != text_) { text_ = v.text; if (v.face == REPLYING) pages_ = paginate(l, text_); page_ = -1; }
      const int p = v.face == REPLYING ? (int) page_at(pages_, v.t) : 0;
      if (p != page_) { if (!full) clear_text(l, v.face); write(l, v.face, p); page_ = p; }
      if (full && v.face == IDLE) {
        for (int i = 0; i < 2; i++) draw_shape(l, {171 + 18 * i - 5, 329, 171 + 18 * i + 6, 340}, i ? Rgb{86, 101, 110} : EYE_WHITE,
                                                 [&](float x, float y) { return std::max(0.f, std::min(1.f, 4.5f - length(x - 171.5f - 18 * i, y - 334.5f))); });
      }
    }
    if (v.page != P_DETAIL) arc_moving_ = false;
    shown_page_ = v.page; face_ = v.face; which_ = v.which; shown_list_ = v.list; ready_ = true;
  }

  template<class L> void clear_text(L &l, Face c) {
    const Box z = c == REPLYING ? Box{0, FIRST_LINE - LINE_HEIGHT / 2 - 2, 360, 345} : c == ASLEEP ? Box{70, 195, 290, 290} : Box{50, 256, 310, 312};
    for (int y = z.y0; y < z.y1; y++) for (int x = z.x0; x < z.x1; x++)
      if ((x - C) * (x - C) + (y - C) * (y - C) < 164 * 164) l.pixel(x, y, BLACK);
  }
  template<class L> void write(L &l, Face c, int p) {
    if (c == REPLYING) {
      int y = FIRST_LINE;
      for (auto &r : pages_[p]) { l.text(C, y, REPLY, WHITE, BLACK, r.c_str()); y += LINE_HEIGHT; }
    } else if (c == ASLEEP) l.text(C, 240, CLOCK_LARGE, {127, 145, 155}, BLACK, text_.c_str());
    else if (c == IDLE) l.text(C, 284, !text_.empty() && text_[0] <= '9' ? CLOCK : TITLE, EYE_WHITE, BLACK, text_.c_str());
    else {
      const Rgb k = c == DOZING ? Rgb{127, 145, 155} : c == LISTENING || c == WAKING ? Rgb{0, 220, 120} : c == THINKING ? Rgb{255, 200, 0} : Rgb{255, 138, 130};
      if (l.width(TITLE, text_.c_str()) <= 220) { l.text(C, 284, TITLE, k, BLACK, text_.c_str()); return; }
      // Long notice: two lines, split at the space closest to the middle.
      size_t split_at = std::string::npos;
      for (size_t i = 0; i < text_.size(); i++)
        if (text_[i] == ' ' && (split_at == std::string::npos || std::abs((int) (2 * i - text_.size())) < std::abs((int) (2 * split_at - text_.size())))) split_at = i;
      if (split_at == std::string::npos) { l.text(C, 284, NAME, k, BLACK, text_.c_str()); return; }
      l.text(C, 268, NAME, k, BLACK, text_.substr(0, split_at).c_str());
      l.text(C, 296, NAME, k, BLACK, text_.substr(split_at + 1).c_str());
    }
  }
  bool ready_ = false, arc_moving_ = false;
  Page shown_page_ = P_FACE;
  int which_ = 0;
  List shown_list_ = L_MODE;
  Transition transition_;
  uint32_t since_ = 0;
  int done_ = 0;
  float arc_ = 0;
  Rgb arc_color_ = BLACK;
  std::vector<Elem> elems_;
  Face face_ = IDLE;
  Scene previous_;
  std::string text_, signatures_[4];
  std::vector<std::vector<std::string>> pages_;
  int page_ = -1;
};

// The board's only instances.
inline View view;
inline Renderer renderer;

}  // namespace face
