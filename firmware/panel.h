// Option screens of each device: what is seen, what is tapped and which order goes out. Independent of ESPHome.
#pragma once
#include "face.h"
#include <cstdlib>

namespace face {

enum Page { P_FACE, P_BUTTONS, P_DETAIL, P_PICKER };
enum List { L_MODE, L_FAN, L_COLOR, L_WHITE, L_SUCTION, L_WATER };
enum { AC = 1, LIVING_AC = 2, LIGHT = 0, ROBOT = 3 };
enum Action { NO_ACTION = 0, BACK, MINUS, PLUS, TOGGLE, CLEAN, PAUSE, DOCK };
static constexpr int PICK = 20, OPTION = 40;  // + list, + option
enum TransitionKind { STILL, OPEN, CLOSE };
struct Transition { TransitionKind kind = STILL; int x = C, y = C; };

static constexpr Rgb DARK{42, 51, 56}, SOFT{169, 184, 192}, SKY{108, 203, 255}, GREEN{127, 227, 166};
struct Option { const char *key, *name; int icon; Rgb color; };
inline const std::vector<Option> &options(List l) {
  static const std::vector<Option> T[] = {
      {{"cool", "Frío", I_SNOW, SKY}, {"heat", "Calor", I_SUN, {255, 154, 82}}, {"auto", "Auto", I_CYCLE, GREEN}, {"fan_only", "Ventilar", I_WIND, {220, 230, 234}}, {"dry", "Secar", I_DROP, {185, 166, 255}}},
      {{"auto", "Auto", I_WIND, SKY}, {"low", "Baja", I_WIND, SKY}, {"medium", "Media", I_WIND, SKY}, {"high", "Alta", I_WIND, SKY}},
      {{"red", "Rojo", -1, {255, 90, 80}}, {"orange", "Naranja", -1, {255, 154, 60}}, {"yellow", "Amarillo", -1, {255, 224, 74}}, {"green", "Verde", -1, {91, 224, 127}}, {"blue", "Azul", -1, {90, 155, 255}}, {"purple", "Violeta", -1, {176, 124, 255}}, {"hotpink", "Rosa", -1, {255, 138, 198}}},
      {{"warm", "Cálido", I_SUN, {255, 196, 107}}, {"neutral", "Neutro", I_SUN, {255, 241, 220}}, {"cool", "Frío", I_SUN, {220, 235, 255}}},
      {{"gentle", "Suave", I_WIND, GREEN}, {"normal", "Normal", I_WIND, GREEN}, {"strong", "Fuerte", I_WIND, GREEN}},
      {{"low", "Poca", I_DROP, SKY}, {"middle", "Media", I_DROP, SKY}, {"high", "Mucha", I_DROP, SKY}}};
  return T[l];
}
inline int find(List l, const std::string &key) {
  auto &o = options(l);
  for (size_t i = 0; i < o.size(); i++) if (key == o[i].key) return i;
  return -1;
}
struct Settings {
  bool on = false, paused = false;
  int number = 24;            // degrees, brightness or battery
  int a = 0, b = 0;           // mode and fan; colour (or -1) and white (or -1); suction and water
  int area = 0;
  bool operator==(const Settings &o) const { return on == o.on && paused == o.paused && number == o.number && a == o.a && b == o.b && area == o.area; }
};
struct Order { int which; std::string what, value; uint32_t due; };

enum Shape { NO_SHAPE, ROUND };
struct Elem {
  int x = 0, y = 0, w = 0, h = 0;  // centred at x, y
  Shape shape = NO_SHAPE;
  Rgb background = BLACK, ink = WHITE;
  int icon = -1, dy = 0, side = 32;
  std::string text;
  Font font = DETAIL;
  int dt = 0, action = NO_ACTION;
  bool edge = false;
  bool operator==(const Elem &o) const {
    return x == o.x && y == o.y && w == o.w && h == o.h && shape == o.shape && background == o.background && ink == o.ink && icon == o.icon && text == o.text && edge == o.edge;
  }
};
struct Arc { float value; Rgb color; };

inline std::vector<std::string> split(const std::string &s) {
  std::vector<std::string> r(1);
  for (char c : s) if (c == '|') r.emplace_back(); else r.back() += c;
  return r;
}

struct View {
  Page page = P_FACE;
  int which = AC;
  List list = L_MODE;
  Transition transition;
  Face face = IDLE;
  std::string text;           // time, notice or reply
  uint32_t t = 0, now = 0;   // milliseconds since this state began; clock
  Button button[4];
  Settings real[4], local[4];   // what the house reported; what is being shown
  std::vector<Order> queue;
  int number = 0, sent[4]{}; // every request has a number: an old answer does not count for a new one
  uint32_t settling[4]{};        // when it said "ok": the new state may arrive a little later
  int ox = C, oy = C;          // where the device was opened from: it closes there

  View() { real[LIGHT].number = local[LIGHT].number = 80; real[LIGHT].a = local[LIGHT].a = -1; real[ROBOT].number = local[ROBOT].number = 100; }

  bool pending(int i) const {
    if (button[i].notice == SENDING) return true;
    for (auto &o : queue) if (o.which == i) return true;
    return false;
  }
  // "26|cool|auto", "80|blue" or "80|warm", "100|strong|high|12". An empty field keeps the previous value.
  void receive_options(int i, const std::string &s) {
    if (s.find('|') == std::string::npos) return;  // "unavailable", "None": the house is restarting
    auto p = split(s);
    p.resize(4);
    auto &r = real[i];
    if (!p[0].empty()) r.number = std::atoi(p[0].c_str());
    if (i == LIGHT) {
      if (!p[1].empty()) { r.a = find(L_COLOR, p[1]); r.b = find(L_WHITE, p[1]); }
    } else {
      const int a = find(i == ROBOT ? L_SUCTION : L_MODE, p[1]), b = find(i == ROBOT ? L_WATER : L_FAN, p[2]);
      if (a >= 0) r.a = a;
      if (b >= 0) r.b = b;
      r.area = std::atoi(p[3].c_str());
    }
    if (!pending(i)) { local[i] = r; settling[i] = 0; }
  }
  void receive_state(int i, const std::string &s) {
    button[i].receive(s);
    real[i].on = button[i].state == "on";
    if (pending(i)) return;
    if (settling[i]) local[i].on = real[i].on;
    else local[i] = real[i];
  }
  void result(int i, const std::string &kind, int request_number = -1) {
    if (request_number >= 0 && request_number != sent[i]) return;
    button[i].result(kind, now);
    if (pending(i)) return;
    if (kind == "ok") settling[i] = std::max<uint32_t>(1, now);
    else { local[i] = real[i]; settling[i] = 0; }
  }
  // The last tap wins: it replaces equal waiting ones, and on, off, clean... replace each other.
  // Repeated taps on + and - wait a moment and go out as a single order.
  void request(int i, const std::string &what, const std::string &value) {
    auto power = [](const std::string &q) { return q == "on" || q == "off" || q == "clean" || q == "pause" || q == "dock"; };
    auto tint = [](const std::string &q) { return q == "color" || q == "white"; };
    for (size_t k = queue.size(); k-- > 0;) {
      auto &o = queue[k];
      if (o.which != i) continue;
      if (o.what == what || (power(o.what) && power(what)) || (tint(o.what) && tint(what))) queue.erase(queue.begin() + k);
      else o.due = now;
    }
    queue.push_back({i, what, value, now + (what == "temp" || what == "brightness" ? 900 : 0)});
  }
  // One at a time per device: the next waits for the previous answer. Returns "12|ac|set|25,cool" or nothing.
  std::string next_order(bool online) {
    static const char *const N[] = {"light", "ac", "living", "robot"};
    for (size_t k = 0; k < queue.size(); k++) {
      Order o = queue[k];
      bool first = true;
      for (size_t j = 0; j < k; j++) if (queue[j].which == o.which) first = false;
      if (!first || button[o.which].notice == SENDING || (int32_t) (now - o.due) < 0) continue;
      queue.erase(queue.begin() + k);
      button[o.which].press(now);
      settling[o.which] = 0;
      sent[o.which] = ++number;
      if (!online) { result(o.which, "offline"); return ""; }
      // The AC is infrared: each order carries everything shown on screen.
      if (o.which == AC || o.which == LIVING_AC) {
        const std::string full = std::to_string(local[o.which].number) + "," + options(L_MODE)[local[o.which].a].key;
        if (o.what == "fan") o.value += "," + full;
        else if (o.what != "off") { o.what = "set"; o.value = full; }
      }
      return std::to_string(number) + "|" + N[o.which] + "|" + o.what + "|" + o.value;
    }
    return "";
  }
  void tick() {
    for (int i = 0; i < 4; i++) {
      const auto previous = button[i].notice;
      button[i].tick(now);
      if (previous == SENDING && button[i].notice != SENDING && !pending(i)) local[i] = real[i];
      if (settling[i] && now - settling[i] > 3000) { settling[i] = 0; if (!pending(i)) local[i] = real[i]; }
    }
  }
  bool busy() const {
    for (int i = 0; i < 4; i++) if (pending(i) || button[i].notice != NO_NOTICE) return true;
    return false;
  }

  void go(Page p, Transition how) { page = p; transition = how; }
  void swipe(int) {
    if (page == P_PICKER) go(P_DETAIL, {CLOSE, C, C});
    else if (page == P_DETAIL) go(P_BUTTONS, {CLOSE, ox, oy});
    else if (page == P_FACE) go(P_BUTTONS, {OPEN, C, C});
    else go(P_FACE, {CLOSE, C, C});
  }
  void toggle(int i) {
    const bool on = !local[i].on;
    local[i].on = on;
    if (i == ROBOT) request(i, on ? "clean" : "dock", "");
    else request(i, on ? "on" : "off", "");
  }
  // Holding a finger on a device turns it on or off.
  bool hold(int x, int y) {
    const int z = page == P_BUTTONS ? zone(x, y) : -1;
    if (z < 0) return false;
    if (!pending(z)) toggle(z);
    return true;
  }
  int action_at(int x, int y) const {
    if (page == P_PICKER && (x - C) * (x - C) + (y - C) * (y - C) < 62 * 62) return BACK;
    for (auto &e : build()) {
      if (!e.action) continue;
      const int mx = e.w / 2 + 5, my = e.h / 2 + 5;
      if (std::abs(x - e.x) <= mx && std::abs(y - e.y) <= my) return e.action;
    }
    return NO_ACTION;
  }
  // On the face it opens the buttons. While talking, the tap is handled outside: it cancels.
  void tap(int x, int y) {
    if (page == P_FACE) { go(P_BUTTONS, {OPEN, x, y}); return; }
    if (page == P_BUTTONS) {
      const int z = zone(x, y);
      if (z == -1) go(P_FACE, {CLOSE, C, C});
      else if (z >= 0) { which = z; ox = x; oy = y; go(P_DETAIL, {OPEN, x, y}); }
      return;
    }
    const int a = action_at(x, y);
    auto &l = local[which];
    if (a == BACK) page == P_PICKER ? go(P_DETAIL, {CLOSE, C, C}) : go(P_BUTTONS, {CLOSE, ox, oy});
    else if (a == PLUS || a == MINUS) {
      const int s = a == PLUS ? 1 : -1;
      l.on = true;
      if (which == LIGHT) { l.number = std::min(100, std::max(10, (l.number + 9 * (s < 0)) / 10 * 10 + 10 * s)); request(which, "brightness", std::to_string(l.number)); }
      else { l.number = std::min(30, std::max(16, l.number + s)); request(which, "temp", std::to_string(l.number)); }
    } else if (a == TOGGLE) toggle(which);
    else if (a == CLEAN) { l.on = true; request(which, "clean", ""); }
    else if (a == PAUSE) { l.on = false; request(which, "pause", ""); }
    else if (a == DOCK) { l.on = false; request(which, "dock", ""); }
    else if (a >= OPTION) {
      const int i = a - OPTION;
      static const char *const QUE[] = {"mode", "fan", "color", "white", "suction", "water"};
      if (list == L_COLOR) { l.a = i; l.b = -1; } else if (list == L_WHITE) { l.b = i; l.a = -1; }
      else if (list == L_MODE || list == L_SUCTION) l.a = i;
      else l.b = i;
      if (which != ROBOT) l.on = true;
      request(which, QUE[list], options(list)[i].key);
      go(P_DETAIL, {OPEN, x, y});
    } else if (a >= PICK) { list = (List) (a - PICK); go(P_PICKER, {OPEN, C, C}); }
  }

  Rgb tint() const {
    const auto &l = local[LIGHT];
    return l.a >= 0 ? options(L_COLOR)[l.a].color : options(L_WHITE)[std::max(0, l.b)].color;
  }
  Arc arc() const {
    const auto &l = local[which];
    const Rgb grey{74, 85, 92};
    if (which == ROBOT) return {std::max(0.f, std::min(1.f, l.number / 100.f)), GREEN};
    if (which == LIGHT) return {l.number / 100.f, l.on ? tint() : grey};
    return {(l.number - 16) / 14.f, l.on ? options(L_MODE)[l.a].color : grey};
  }
  std::string notice(const std::string &normal) const {
    if (pending(which)) return "Mandando...";
    if (button[which].notice != NO_NOTICE || button[which].offline || button[which].state == "bad") return button[which].caption();
    return normal;
  }
  std::vector<Elem> build() const {
    std::vector<Elem> r;
    const auto &l = local[which];
    auto text = [&](int x, int y, int w, int h, Font f, Rgb k, const std::string &s) { Elem e; e.x = x; e.y = y; e.w = w; e.h = h; e.font = f; e.ink = k; e.text = s; r.push_back(e); };
    auto disc = [&](int x, int y, int ic, int ac, Rgb background, Rgb ink) { Elem e; e.x = x; e.y = y; e.w = e.h = 64; e.shape = ROUND; e.background = background; e.ink = ink; e.icon = ic; e.action = ac; r.push_back(e); };
    if (page == P_PICKER) {
      auto &o = options(list);
      static const char *const T[] = {"Modo", "Ventilador", "Color", "Blanco", "Potencia", "Agua"};
      const int sel = list == L_COLOR || list == L_MODE || list == L_SUCTION ? l.a : l.b, n = o.size();
      text(C, 166, 116, 20, DETAIL, SOFT, T[list]);
      text(C, 191, 116, 28, NAME, WHITE, sel >= 0 ? o[sel].name : list == L_COLOR && l.b >= 0 ? "Blanco" : list == L_WHITE && l.a >= 0 ? options(L_COLOR)[l.a].name : "");
      const int w = n > 5 ? 76 : n == 5 ? 90 : 98;
      const float rr = 172 - w / 2.f;
      for (int i = 0; i < n; i++) {
        const float g = -1.5707963f + i * 6.2831853f / n;
        const bool yes = i == sel, plain = list == L_COLOR;
        Elem e; e.x = (int) std::lround(C + rr * std::cos(g)); e.y = (int) std::lround(C + rr * std::sin(g)); e.w = e.h = w; e.shape = ROUND;
        e.background = plain || yes ? o[i].color : DARK; e.ink = plain || yes ? INK : WHITE; e.icon = o[i].icon; e.side = 30; e.dy = -11;
        if (!plain) { e.text = o[i].name; e.dt = 18; }
        e.edge = plain && yes; e.action = OPTION + i;
        r.push_back(e);
      }
      return r;
    }
    static const char *const N[] = {"Luz", "Aire", "Living", "Robot"};
    static const int HALF_WIDTH[] = {20, 22, 33, 32};
    text(C + 8, 50, 90, 32, NAME, WHITE, N[which]); r.back().action = BACK;
    { Elem e; e.x = C + 8 - HALF_WIDTH[which] - 14; e.y = 50; e.w = e.h = 20; e.icon = I_BACK; e.side = 20; e.action = BACK; r.push_back(e); }
    const Rgb grey{127, 145, 155};
    if (which == ROBOT) {
      text(C, 100, 220, 34, TITLE, WHITE, l.on ? "Limpiando" : button[ROBOT].detail.empty() ? "En reposo" : button[ROBOT].state == "off" ? button[ROBOT].detail : "En reposo");
      text(C, 130, 220, 20, DETAIL, SOFT, notice((l.on ? std::to_string(l.area) + " m² - " : std::string()) + "Batería " + std::to_string(l.number) + "%"));
      for (int i = 0; i < 2; i++) {
        Elem e; e.x = i ? 247 : 113; e.y = 177; e.w = 122; e.h = 58; e.shape = ROUND; e.background = i ? DARK : GREEN; e.ink = i ? WHITE : INK;
        e.font = DETAIL; e.text = i ? "A la base" : l.on ? "Pausar" : "Limpiar"; e.action = i ? DOCK : l.on ? PAUSE : CLEAN; r.push_back(e);
      }
      disc(128, 248, I_WIND, PICK + L_SUCTION, DARK, WHITE); disc(232, 248, I_DROP, PICK + L_WATER, DARK, WHITE);
      text(128, 294, 62, 20, DETAIL, SOFT, options(L_SUCTION)[l.a].name); text(232, 294, 62, 20, DETAIL, SOFT, options(L_WATER)[l.b].name);
      return r;
    }
    const bool light = which == LIGHT;
    text(C, 142, 148, 78, light ? CLOCK_LARGE : DEGREES, l.on ? WHITE : grey, std::to_string(l.number) + (light ? "%" : "°"));
    text(C, 194, 200, 20, DETAIL, SOFT, notice(light ? (l.on ? "Prendida" : "Apagada") : l.on ? std::string("Pedido: ") + options(L_MODE)[l.a].name : "Pedido: apagar"));
    disc(72, 142, I_MINUS, MINUS, DARK, WHITE); disc(288, 142, I_PLUS, PLUS, DARK, WHITE);
    const Rgb k = arc().color;
    disc(104, 248, light ? (int) I_DOT : options(L_MODE)[l.a].icon, PICK + (light ? L_COLOR : L_MODE), DARK, light ? tint() : WHITE);
    disc(180, 248, I_POWER, TOGGLE, l.on ? k : DARK, l.on ? INK : WHITE);
    disc(256, 248, light ? I_SUN : I_WIND, PICK + (light ? L_WHITE : L_FAN), DARK, WHITE);
    text(104, 294, 62, 20, DETAIL, SOFT, light ? "Color" : options(L_MODE)[l.a].name);
    text(256, 294, 62, 20, DETAIL, SOFT, light ? "Blanco" : options(L_FAN)[l.b].name);
    return r;
  }
};

template<class L> void draw_elem(L &l, const Elem &e) {
  const int x0 = e.x - e.w / 2, y0 = e.y - e.h / 2;
  const float esc = 24.f / e.side;
  if (e.shape == NO_SHAPE && e.icon < 0) for (int y = y0; y < y0 + e.h; y++) l.row(x0, x0 + e.w, y, BLACK);
  else for (int y = y0; y < y0 + e.h; y++) for (int x = x0; x < x0 + e.w; x++) {
    const float px = x + 0.5f, py = y + 0.5f;
    Rgb k = BLACK;
    if (e.shape == ROUND) {
      const float d = rounded(px, py, e.x, e.y, e.w, e.h);
      k = blend(BLACK, e.background, 0.5f - d);
      if (e.edge && d > -10) k = d > -5 ? blend(BLACK, WHITE, 0.5f - d) : blend(e.background, BLACK, d + 9.5f);
    }
    const float ix = (px - e.x + e.side / 2.f) * esc, iy = (py - e.y - e.dy + e.side / 2.f) * esc;
    if (e.icon >= 0 && ix > -1 && iy > -1 && ix < 25 && iy < 25) k = blend(k, e.ink, (1.15f - icon(e.icon, ix, iy)) / esc + 0.5f);
    l.pixel(x, y, k);
  }
  if (!e.text.empty()) l.text(e.x, e.y + e.dt, e.font, e.ink, e.shape == ROUND ? e.background : BLACK, e.text.c_str());
}
// 270° ring with round ends. With "previous", only the pixels that change.
template<class L> void draw_arc(L &l, float v, Rgb color, const float *previous, Rgb previous_color) {
  const Rgb background{32, 39, 43};
  struct Tip { float x, y; explicit Tip(float g) : x(167 * std::cos((135 + g) / 57.29578f)), y(167 * std::sin((135 + g) / 57.29578f)) {} };
  const Tip start(0), payload_of(270), pv(270 * v), pa(270 * (previous ? *previous : v));
  auto coverage = [&](float px, float py, float ang, float r, float until, const Tip &p) {
    return 7.5f - (ang <= until ? std::fabs(r - 167) : std::min(length(px - start.x, py - start.y), length(px - p.x, py - p.y)));
  };
  auto ink = [&](float px, float py, float ang, float r, float val, const Tip &p, Rgb c) {
    const Rgb base = blend(BLACK, background, coverage(px, py, ang, r, 270, payload_of));
    return val > 0.004f ? blend(base, c, coverage(px, py, ang, r, 270 * val, p)) : base;
  };
  for (int y = 4; y < 312; y++) {
    const float py = y + 0.5f - C;
    const int xo = (int) std::sqrt(std::max(0.f, 176.f * 176 - py * py)) + 1, xi = std::fabs(py) < 158 ? (int) std::sqrt(158.f * 158 - py * py) : 0;
    for (int s = xi; s < std::min(xo, 180); s++) for (int side = -1; side <= 1; side += 2) {
      const float px = side * (s + 0.5f), r = length(px, py);
      float ang = std::atan2(py, px) * 57.29578f - 135;
      if (ang < 0) ang += 360;
      const int x = side > 0 ? C + s : C - 1 - s;
      // Only what lies between the old and the new value changes.
      if (previous && color == previous_color) {
        const float a = 270 * std::min(*previous, v) - 5, b = 270 * std::max(*previous, v) + 5;
        if (ang < a || (ang > b && ang < 354)) continue;
      }
      const Rgb n = ink(px, py, ang, r, v, pv, color);
      if (previous && n == ink(px, py, ang, r, *previous, pa, previous_color)) continue;
      l.pixel(x, y, n);
    }
  }
}

}  // namespace face
