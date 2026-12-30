// Face drawing and logic, independent of ESPHome: it also builds and is tested on the PC.
// L (canvas) provides: pixel(x,y,Rgb), text(cx,cy,Font,Rgb,background,const char*), width(Font,const char*), row(x0,x1,y,Rgb).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace face {

struct Rgb {
  uint8_t r, g, b;
  bool operator==(const Rgb &o) const { return r == o.r && g == o.g && b == o.b; }
};
enum Font { CLOCK, CLOCK_LARGE, TITLE, REPLY, NAME, DETAIL, DEGREES };
enum Face { IDLE, LISTENING, THINKING, REPLYING, ERROR, ASLEEP, DOZING, WAKING };
enum Notice { NO_NOTICE, SENDING, FAILED, UNSURE };

static constexpr Rgb BLACK{0, 0, 0}, EYE_WHITE{234, 246, 255}, EYE_ASLEEP{92, 109, 118}, GREY{74, 85, 92}, OFF_GREY{32, 39, 43},
    RED{255, 90, 80}, INK{16, 19, 21}, WHITE{255, 255, 255};
static constexpr int C = 180;

// --- Logic ---
enum Gesture { TAP, SWIPE, NO_GESTURE };
inline Gesture gesture(int x0, int y0, int x1, int y1) {
  const int dx = std::abs(x1 - x0), dy = std::abs(y1 - y0);
  if (dx > 45 && dx > dy) return SWIPE;
  return dx <= 45 && dy <= 45 ? TAP : NO_GESTURE;
}
// 0 light, 1 AC, 2 living room AC, 3 robot; -1 the small face in the middle; -2 the gap.
inline int zone(int x, int y) {
  const int dx = x - C, dy = y - C;
  if (dx * dx + dy * dy <= 40 * 40) return -1;
  if (std::abs(dx) < 3 || std::abs(dy) < 3) return -2;
  return (dx > 0 ? 1 : 0) + (dy > 0 ? 2 : 0);
}
enum Sleep { AWAKE, DOZING_OFF, SLEEPING };
static constexpr uint32_t DOZE_AT = 25000, SLEEP_AT = 30000;
inline Sleep sleep_state(uint32_t unused) { return unused >= SLEEP_AT ? SLEEPING : unused >= DOZE_AT ? DOZING_OFF : AWAKE; }
// States arrive as "on|Prendida", "off|Apagada" or "bad|Sin señal".
struct Button {
  std::string state, detail, notice_text;
  Notice notice = NO_NOTICE;
  uint32_t since = 0;
  bool offline = false;  // Home Assistant is gone: the last thing it said may be stale
  void receive(const std::string &s) {
    const auto p = s.find('|');
    if (p == std::string::npos) { state = "bad"; detail = "Sin señal"; return; }
    state = s.substr(0, p);
    detail = s.substr(p + 1);
  }
  // Returns whether the order must be sent: only one at a time.
  bool press(uint32_t now) {
    if (notice == SENDING) return false;
    notice = SENDING; since = now;
    return true;
  }
  void result(const std::string &kind, uint32_t now) {
    if (kind == "ok") { notice = NO_NOTICE; return; }
    notice = kind == "unsure" ? UNSURE : FAILED;
    notice_text = kind == "unsure" ? "Sin confirmar" : kind == "offline" ? "Sin conexión" : kind == "blocked" ? "Bloqueado" : "No responde";
    since = now;
  }
  void tick(uint32_t now) {
    if (notice == SENDING && now - since > 15000) result("bad", now);
    else if ((notice == FAILED || notice == UNSURE) && now - since > 4000) notice = NO_NOTICE;
  }
  std::string caption() const { return notice == SENDING ? "Mandando..." : notice != NO_NOTICE ? notice_text : offline ? "Sin conexión" : detail; }
};

// Free width inside the circle for a line centred at y.
inline int width_at(int y, int height) {
  const int d = std::max(std::abs(y - height / 2 - C), std::abs(y + height / 2 - C)), r = 160;
  return d >= r ? 0 : 2 * (int) std::sqrt((float) (r * r - d * d));
}
static constexpr int LINE_HEIGHT = 29, FIRST_LINE = 188, LINES = 5;
// Splits the reply into pages of up to 5 lines that fit in the circle.
template<class L> std::vector<std::vector<std::string>> paginate(L &l, const std::string &t) {
  std::vector<std::vector<std::string>> pages(1);
  std::string line, word;
  auto fits = [&](const std::string &s) {
    return l.width(REPLY, s.c_str()) <= width_at(FIRST_LINE + LINE_HEIGHT * (int) pages.back().size(), LINE_HEIGHT);
  };
  auto flush_line = [&]() {
    if (line.empty()) return;
    pages.back().push_back(line);
    line.clear();
    if ((int) pages.back().size() == LINES) pages.emplace_back();
  };
  auto close = [&]() {
    if (word.empty()) return;
    if (!line.empty() && fits(line + " " + word)) line += " " + word;
    else {
      flush_line();
      // A single word that does not fit (a web address) is split without breaking UTF-8 letters.
      while (!fits(word)) {
        size_t n = word.size();
        do { do n--; while (n > 1 && (word[n] & 0xC0) == 0x80); } while (n > 1 && !fits(word.substr(0, n)));
        line = word.substr(0, n);
        word = word.substr(n);
        flush_line();
      }
      line = word;
    }
    word.clear();
  };
  for (char c : t) { if (c == ' ' || c == '\n' || c == '\t') close(); else word += c; }
  close();
  flush_line();
  if (pages.size() > 1 && pages.back().empty()) pages.pop_back();
  return pages;
}
// Follows the voice: about 11 letters per second.
inline size_t page_at(const std::vector<std::vector<std::string>> &p, uint32_t ms) {
  uint32_t payload_of = 0;
  for (size_t i = 0; i + 1 < p.size(); i++) {
    for (auto &r : p[i]) payload_of += (r.size() + 1) * 1000 / 11;
    if (ms < payload_of) return i;
  }
  return p.empty() ? 0 : p.size() - 1;
}

// --- Drawing ---
inline Rgb blend(Rgb a, Rgb b, float k) {
  k = std::min(1.f, std::max(0.f, k));
  return {(uint8_t) (a.r + (b.r - a.r) * k), (uint8_t) (a.g + (b.g - a.g) * k), (uint8_t) (a.b + (b.b - a.b) * k)};
}
struct Box {
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // x1, y1 excluded
  bool empty() const { return x1 <= x0 || y1 <= y0; }
  Box merged(const Box &o) const {
    if (empty()) return o;
    if (o.empty()) return *this;
    return {std::min(x0, o.x0), std::min(y0, o.y0), std::max(x1, o.x1), std::max(y1, o.y1)};
  }
};
template<class L> void fill(L &l, Box c, Rgb k) {
  for (int y = c.y0; y < c.y1; y++) for (int x = c.x0; x < c.x1; x++) l.pixel(x, y, k);
}
inline float length(float x, float y) { return std::sqrt(x * x + y * y); }  // much faster than hypot
inline float rounded(float px, float py, float cx, float cy, float w, float h) {
  const float r = std::min(w, h) / 2;
  const float qx = std::fabs(px - cx) - w / 2 + r, qy = std::fabs(py - cy) - h / 2 + r;
  if (qx <= 0 || qy <= 0) return std::max(qx, qy) - r;  // away from the corners the root is not needed
  const float ax = std::max(qx, 0.f), ay = std::max(qy, 0.f);
  return std::sqrt(ax * ax + ay * ay) + std::min(std::max(qx, qy), 0.f) - r;
}
inline float segment(float px, float py, float x1, float y1, float x2, float y2) {
  const float dx = x2 - x1, dy = y2 - y1;
  const float t = std::min(1.f, std::max(0.f, ((px - x1) * dx + (py - y1) * dy) / (dx * dx + dy * dy + 1e-6f)));
  return length(px - x1 - t * dx, py - y1 - t * dy);
}

struct Eye {
  int cx = 0, cy = 0, w = 0, h = 0, droop = 0;  // droop: 1 left sad, -1 right sad
  bool operator==(const Eye &o) const { return cx == o.cx && cy == o.cy && w == o.w && h == o.h && droop == o.droop; }
  Box box() const { return w ? Box{cx - w / 2 - 2, cy - h / 2 - 2, cx + w / 2 + 3, cy + h / 2 + 3} : Box{}; }
  float coverage(float x, float y) const {
    if (!w) return 0;
    float k = std::min(1.f, std::max(0.f, 0.5f - rounded(x, y, cx, cy, w, h)));
    if (droop) {
      // Slanted eyelid: drops 34 px outwards.
      const float outside = droop > 0 ? (cx + w / 2.f + 6 - x) : (x - cx + w / 2.f + 6);
      const float edge = cy - h / 2.f - 6 + 40.f * outside / (w + 12);
      k *= std::min(1.f, std::max(0.f, y - edge));
    }
    return k;
  }
};
struct Mouth {
  int cx = 0, cy = 0, w = 0, top = 0, bottom = 0;  // half width; bulge of each curve. Equal: a line.
  bool operator==(const Mouth &o) const { return cx == o.cx && cy == o.cy && w == o.w && top == o.top && bottom == o.bottom; }
  Box box() const {
    if (!w) return {};
    return {cx - w - 6, cy + std::min({top, bottom, 0}) - 6, cx + w + 7, cy + std::max({top, bottom, 0}) + 7};
  }
  float coverage(float x, float y) const {
    if (!w) return 0;
    const float u = (x - cx) / w, v = y - cy, q = 1 - u * u;
    if (u > -1 && u < 1 && v > top * q && v < bottom * q) return 1;
    // True distance to each curve, in 8 segments: round ends and even thickness.
    float d = 99;
    for (int c = 0; c < (top == bottom ? 1 : 2); c++) {
      const int f = c ? bottom : top;
      for (int i = 0; i < 8; i++) {
        const float a = i / 4.f - 1, b = a + 0.25f;
        if (x - cx < a * w - 6 || x - cx > b * w + 6) continue;
        d = std::min(d, segment(x - cx, v, a * w, f * (1 - a * a), b * w, f * (1 - b * b)));
      }
    }
    return std::min(1.f, std::max(0.f, 5.f - d));
  }
};
struct Ring {
  int thickness = 0, angle = -1;  // angle -1: full
  Rgb color = BLACK;
  bool operator==(const Ring &o) const { return thickness == o.thickness && angle == o.angle && color == o.color; }
};
struct Scene {
  Eye left, right;
  Mouth mouth;
  Ring ring;
  Rgb eye = EYE_WHITE;
};

// Smoothed value between points (time, value).
template<size_t N> float curve(const float (&p)[N][2], float t) {
  if (t <= p[0][0]) return p[0][1];
  for (size_t i = 1; i < N; i++) if (t < p[i][0]) {
    float k = (t - p[i - 1][0]) / (p[i][0] - p[i - 1][0]);
    k = k * k * (3 - 2 * k);
    return p[i - 1][1] + (p[i][1] - p[i - 1][1]) * k;
  }
  return p[N - 1][1];
}
inline Scene scene(Face c, uint32_t t) {
  Scene e;
  int w = 56, h = 84, y = 138, dx = 0, sep = 116;
  if (c == LISTENING) { w = 76; h = 104; y = 132; sep = 124; }
  else if (c == THINKING) { h = 68; y = 122; dx = (int) std::lround(std::sin(t / 520.f) * 24); }
  else if (c == REPLYING) { w = 38; h = 46; y = 76; sep = 90; }
  else if (c == ERROR) { h = 66; y = 130; }
  else if (c == ASLEEP) { w = 60; h = 9; y = 150; e.eye = EYE_ASLEEP; }
  else if (c == DOZING) {
    // Yawns, eyes close, nods, opens them a little and gives up.
    static const float OPEN[][2] = {{0, 84}, {900, 40}, {1700, 34}, {2300, 62}, {3000, 26}, {3300, 14}, {3600, 40}, {4600, 9}};
    static const float DROP[][2] = {{0, 138}, {900, 134}, {2300, 138}, {3200, 160}, {3500, 142}, {4600, 156}};
    h = (int) std::lround(curve(OPEN, t));
    y = (int) std::lround(curve(DROP, t));
  } else if (c == WAKING) {
    // Eyes pop open, more than needed, and settle. The green ring is already there: it listens from the start.
    static const float OPEN[][2] = {{0, 9}, {120, 9}, {380, 124}, {560, 118}, {760, 98}, {880, 104}};
    static const float WIDTH[][2] = {{0, 60}, {120, 60}, {380, 88}, {560, 86}, {880, 76}};
    h = (int) std::lround(curve(OPEN, t));
    w = (int) std::lround(curve(WIDTH, t));
    y = 132; sep = 124;
  }
  if ((c == IDLE || c == REPLYING) && t % 3800 > 3620) { h = 8; y += 6; }
  e.left = {C + dx - sep / 2, y, w, h, c == ERROR ? 1 : 0};
  e.right = {C + dx + sep / 2, y, w, h, c == ERROR ? -1 : 0};
  if (c == IDLE) e.mouth = {C, 214, 28, 11, 11};
  else if (c == LISTENING) e.mouth = {C, 218, 12, 0, 0};
  else if (c == THINKING) e.mouth = {C, 208, 14, 0, 0};
  else if (c == ERROR) e.mouth = {C, 224, 28, -11, -11};
  else if (c == DOZING) {
    static const float YAWN[][2] = {{0, 11}, {500, 3}, {1000, 34}, {1700, 34}, {2200, 0}};
    const int a = (int) std::lround(curve(YAWN, t));
    e.mouth = t < 450 ? Mouth{C, 214, 28, a, a} : Mouth{C, 212, 16, a > 6 ? -a / 3 : 0, a > 6 ? a : 0};
  } else if (c == WAKING) e.mouth = {C, 216, 12, t > 150 && t < 700 ? -7 : 0, t > 150 && t < 700 ? 12 : 0};
  else if (c == REPLYING) {
    const float a = 5 + std::fabs(std::sin(t / 130.f) * std::sin(t / 410.f + 1)) * 13;
    e.mouth = {C, 130, 20, (int) std::lround(-a / 4), (int) std::lround(a)};
  }
  if (c == LISTENING || c == WAKING) e.ring = {(int) std::lround(12 + std::sin(t / 260.f) * 5), -1, {0, 220, 120}};
  else if (c == THINKING) e.ring = {10, (int) (t / 5 % 360), {255, 200, 0}};
  else if (c == REPLYING) e.ring = {10, -1, {30, 155, 255}};
  else if (c == ERROR) e.ring = {10, -1, RED};
  return e;
}

// With "previous" it only writes the pixels that change: that keeps the ring fluid while listening or speaking.
template<class L> void draw_ring(L &l, const Ring &a, const Ring *previous) {
  const int g = std::max(a.thickness, previous ? previous->thickness : 0);
  if (g <= 0) return;
  struct Coverage {
    float dentro, ux, uy; bool arc, present;
    explicit Coverage(const Ring &a) : dentro(178.f - a.thickness), arc(a.angle >= 0), present(a.thickness > 0) {
      const float rad = a.angle * 3.14159265f / 180;
      ux = std::cos(rad); uy = std::sin(rad);
    }
    float action_at(float px, float py, float r) const {
      if (!present) return 0;
      float k = std::min(std::min(1.f, std::max(0.f, 178.5f - r)), std::min(1.f, std::max(0.f, r - dentro)));
      if (arc) k *= std::min(1.f, std::max(0.f, (px * ux + py * uy) - r * 0.656f + 0.5f));  // 98° arc
      return k;
    }
  };
  const Coverage fresh(a), old(previous ? *previous : a);
  const bool same_color = previous && previous->color == a.color;
  const int ro = 180, ri = 178 - g - 2;
  for (int y = 0; y < 360; y++) {
    const float py = y + 0.5f - C;
    const int xo = (int) std::ceil(std::sqrt(std::max(0.f, ro * ro - py * py)));
    const int xi = std::fabs(py) < ri ? (int) std::sqrt(ri * ri - py * py) : 0;
    for (int s = xi; s < xo; s++) for (int side = -1; side <= 1; side += 2) {
      const float px = side * (s + 0.5f), r = std::sqrt(px * px + py * py);
      const float k = fresh.action_at(px, py, r);
      if (same_color && k == old.action_at(px, py, r)) continue;
      l.pixel(side > 0 ? C + s : C - 1 - s, y, blend(BLACK, a.color, k));
    }
  }
}
template<class L, class F> void draw_shape(L &l, Box c, Rgb k, F coverage) {
  for (int y = c.y0; y < c.y1; y++) for (int x = c.x0; x < c.x1; x++) l.pixel(x, y, blend(BLACK, k, coverage(x + 0.5f, y + 0.5f)));
}
// Paints only the pixels that change between the previous shape and the new one.
template<class L, class T> void morph(L &l, const T &n, const T &a, Rgb k, bool full) {
  if (!full && n == a) return;
  const Box c = full ? n.box() : n.box().merged(a.box());
  for (int y = c.y0; y < c.y1; y++) for (int x = c.x0; x < c.x1; x++) {
    const float v = n.coverage(x + 0.5f, y + 0.5f);
    if (full || v != a.coverage(x + 0.5f, y + 0.5f)) l.pixel(x, y, blend(BLACK, k, v));
  }
}
// Redraws only what changed since the previous scene.
template<class L> void draw_scene(L &l, const Scene &n, const Scene &a, bool full) {
  if (full || !(n.ring == a.ring)) draw_ring(l, n.ring, full ? nullptr : &a.ring);
  morph(l, n.left, a.left, n.eye, full);
  morph(l, n.right, a.right, n.eye, full);
  morph(l, n.mouth, a.mouth, n.eye, full);
}

enum Icon { I_BULB, I_SNOW, I_SNOW2, I_ROBOT, I_SUN, I_CYCLE, I_WIND, I_DROP, I_POWER, I_MINUS, I_PLUS, I_BACK, I_DOT };
inline float icon(int which, float x, float y) {  // distance to the stroke, on a 24-unit grid
  auto ring = [&](float cx, float cy, float r) { return std::fabs(length(x - cx, y - cy) - r); };
  // Arc between two angles in degrees, clockwise (0 = right).
  auto arc = [&](float cx, float cy, float r, float g0, float g1) {
    float a = std::atan2(y - cy, x - cx) * 57.29578f - g0;
    while (a < 0) a += 360;
    if (a <= g1 - g0) return ring(cx, cy, r);
    auto tip = [&](float g) { return length(x - cx - r * std::cos(g / 57.29578f), y - cy - r * std::sin(g / 57.29578f)); };
    return std::min(tip(g0), tip(g1));
  };
  switch (which) {
    case I_SUN: {
      float d = ring(12, 12, 4.3f);
      for (int i = 0; i < 8; i++) { const float a = i * 0.7853982f, s = std::sin(a), c = std::cos(a); d = std::min(d, segment(x, y, 12 + 8 * c, 12 + 8 * s, 12 + 10 * c, 12 + 10 * s)); }
      return d;
    }
    case I_CYCLE:
      return std::min({arc(12, 12, 8, 180, 318), arc(12, 12, 8, 0, 138), segment(x, y, 18, 2.7f, 18, 7), segment(x, y, 18, 7, 13.7f, 7), segment(x, y, 6, 21.3f, 6, 17), segment(x, y, 6, 17, 10.3f, 17)});
    case I_WIND:
      return std::min({segment(x, y, 3, 8.6f, 14, 8.6f), arc(14, 5.8f, 2.8f, 190, 450), segment(x, y, 3, 12.6f, 19, 12.6f), arc(19, 15.2f, 2.6f, 270, 520), segment(x, y, 3, 16.6f, 10, 16.6f), arc(10, 18.9f, 2.3f, 270, 520)});
    case I_DROP: return y > 12.6f ? arc(12, 14.8f, 6.4f, -20, 200) : std::min(segment(x, y, 12, 3, 6, 12.6f), segment(x, y, 12, 3, 18, 12.6f));
    case I_POWER: return std::min(segment(x, y, 12, 3, 12, 12), arc(12, 12.6f, 8, -48, 228));
    case I_MINUS: return segment(x, y, 5, 12, 19, 12);
    case I_PLUS: return std::min(segment(x, y, 5, 12, 19, 12), segment(x, y, 12, 5, 12, 19));
    case I_BACK: return std::min(segment(x, y, 15, 5, 8, 12), segment(x, y, 8, 12, 15, 19));
    case I_DOT: return std::max(0.f, length(x - 12, y - 12) - 6);
  }
  if (which == 0) {
    float d = y < 13.6f ? ring(12, 8.8f, 6.3f) : 99;
    d = std::min({d, segment(x, y, 8, 13.6f, 9, 16), segment(x, y, 16, 13.6f, 15, 16), segment(x, y, 9, 18.2f, 15, 18.2f)});
    return std::min(d, segment(x, y, 10.2f, 21.5f, 13.8f, 21.5f));
  }
  if (which == 3) return std::min({ring(12, 12, 9), segment(x, y, 4, 9, 20, 9), ring(12, 15, 2.6f), segment(x, y, 12, 6, 12.1f, 6)});
  // Snowflake: 6 branches with two tips each, computed once.
  struct Snowflake {
    float t[18][4];
    Snowflake() {
      static const float base[3][4] = {{0, 0, 0, -10}, {2.5f, -8.5f, 0, -6}, {-2.5f, -8.5f, 0, -6}};
      for (int i = 0; i < 18; i++) {
        const float a = i / 3 * 1.0471976f, s = std::sin(a), c = std::cos(a);
        for (int j = 0; j < 4; j += 2) {
          t[i][j] = 12 + base[i % 3][j] * c - base[i % 3][j + 1] * s;
          t[i][j + 1] = 12 + base[i % 3][j] * s + base[i % 3][j + 1] * c;
        }
      }
    }
  };
  static const Snowflake snowflake;
  float d = 99;
  for (auto &t : snowflake.t) d = std::min(d, segment(x, y, t[0], t[1], t[2], t[3]));
  return d;
}
inline void button_colors(const Button &b, int i, Rgb &background, Rgb &ink) {
  static constexpr Rgb ON_COLORS[] = {{255, 201, 60}, {108, 203, 255}, {108, 203, 255}, {127, 227, 166}};
  background = OFF_GREY; ink = WHITE;
  if (b.notice == FAILED || (b.notice == NO_NOTICE && !b.offline && b.state == "bad")) { background = {255, 122, 112}; ink = INK; }
  else if (b.notice != NO_NOTICE) background = GREY;
  else if (b.offline) return;
  else if (b.state == "on") { background = ON_COLORS[i]; ink = INK; }
}
template<class L> void draw_button(L &l, int i, const Button &b) {
  static const char *NAMES[] = {"Luz", "Aire", "Living", "Robot"};
  Rgb background, ink;
  button_colors(b, i, background, ink);
  const int x0 = i % 2 ? 183 : 0, y0 = i > 1 ? 183 : 0, cx = i % 2 ? 252 : 108, top = i > 1 ? 210 : 52;
  for (int y = y0; y < y0 + 177; y++) {
    // Whole rows at once, and pixel by pixel only the icon and the edge of the small face.
    const int dy = y - C, m = (int) std::sqrt((float) std::max(0, 181 * 181 - dy * dy));
    const int a = std::max(x0, C - m), b = std::min(x0 + 177, C + m), middle = std::abs(dy) < 41 ? 41 : 0;
    const int a2 = i % 2 ? std::max(a, C + middle) : a, b2 = i % 2 ? b : std::min(b, C - middle);
    if (y >= top && y < top + 40) { l.row(a2, cx - 20, y, background); l.row(cx + 20, b2, y, background); } else l.row(a2, b2, y, background);
  }
  for (int y = top; y < top + 40; y++) for (int x = cx - 20; x < cx + 20; x++)
    l.pixel(x, y, blend(background, ink, (1.f - icon(i, (x + 0.5f - cx + 20) * 0.6f, (y + 0.5f - top) * 0.6f)) / 0.6f + 0.5f));
  for (int y = std::max(y0, C - 41); y < std::min(y0 + 177, C + 41); y++) for (int x = std::max(x0, C - 41); x < std::min(x0 + 177, C + 41); x++) {
    const float d = length(x + 0.5f - C, y + 0.5f - C);
    if (d >= 37) l.pixel(x, y, blend(BLACK, background, d - 38));
  }
  l.text(cx, top + 56, NAME, ink, background, NAMES[i]);
  l.text(cx, top + 80, DETAIL, ink, background, b.caption().c_str());
}
template<class L> void draw_small_face(L &l) {
  const Eye a{C - 9, C - 5, 11, 18, 0}, b{C + 9, C - 5, 11, 18, 0};
  for (int y = 143; y < 217; y++) for (int x = 143; x < 217; x++) {
    const float px = x + 0.5f, py = y + 0.5f;
    if (length(px - C, py - C) >= 37) continue;
    const float u = (px - C) / 7, v = py - 192 - 3 * (1 - std::min(1.f, u * u));
    const float m = std::fabs(u) < 1 ? std::fabs(v) : length(std::fabs(px - C) - 7, v);
    l.pixel(x, y, blend(BLACK, EYE_WHITE, a.coverage(px, py) + b.coverage(px, py) + std::max(0.f, std::min(1.f, 2.f - m))));
  }
}

}  // namespace face
