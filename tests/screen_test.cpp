// Tests firmware/*.h on the PC. Run by tests/screen.py, which also builds the image sheet.
#include "../firmware/renderer.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
using namespace face;

struct Canvas {
  std::vector<uint8_t> px = std::vector<uint8_t>(360 * 360 * 3, 60);
  struct T { int x, y, f; Rgb k, background; std::string s; };
  std::vector<T> texts;
  std::vector<uint8_t> frame = px; bool to_screen = true;
  void direct(bool d) { to_screen = d; }
  void row(int a, int b, int y, Rgb k) { for (int x = a; x < b; x++) pixel(x, y, k); }
  void flush(int x, int y) { painted++; x0 = std::min(x0, x); x1 = std::max(x1, x); std::copy_n(&frame[(y * 360 + x) * 3], 3, &px[(y * 360 + x) * 3]); }
  long painted = 0; int outside = 0, x0 = 999, x1 = -1;
  void pixel(int x, int y, Rgb k) {
    if (x < 0 || y < 0 || x > 359 || y > 359) { outside++; return; }
    uint8_t *m = &frame[(y * 360 + x) * 3]; m[0] = k.r; m[1] = k.g; m[2] = k.b;
    if (!to_screen) return;
    painted++; x0 = std::min(x0, x); x1 = std::max(x1, x); std::copy_n(m, 3, &px[(y * 360 + x) * 3]);
  }
  void text(int x, int y, Font f, Rgb k, Rgb background, const char *s) { texts.push_back({x, y, f, k, background, s}); }
  int width(Font f, const char *s) {
    static const float per_letter[] = {20, 31, 15.5, 12.6, 13.5, 8.8, 45};
    int n = 0; for (; *s; s++) n += (*s & 0xC0) != 0x80;
    return (int) (n * per_letter[f]);
  }
  void save(const char *folder, const char *n) {
    std::string b = std::string(folder) + "/" + n;
    FILE *f = fopen((b + ".ppm").c_str(), "wb"); fprintf(f, "P6 360 360 255\n"); fwrite(px.data(), 1, px.size(), f); fclose(f);
    f = fopen((b + ".txt").c_str(), "w");
    for (auto &t : texts) fprintf(f, "%d\t%d\t%d\t%d,%d,%d\t%s\n", t.x, t.y, t.f, t.k.r, t.k.g, t.k.b, t.s.c_str());
    fclose(f);
  }
};
int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

int main(int n, char **a) {
  const char *folder = a[1];
  CHECK(gesture(300, 180, 100, 190) == SWIPE); CHECK(gesture(100, 180, 300, 170) == SWIPE);
  CHECK(gesture(100, 100, 110, 95) == TAP); CHECK(gesture(180, 60, 185, 300) == NO_GESTURE);
  CHECK(zone(90, 90) == 0); CHECK(zone(270, 90) == 1); CHECK(zone(90, 270) == 2); CHECK(zone(270, 270) == 3);
  CHECK(zone(180, 180) == -1); CHECK(zone(205, 200) == -1); CHECK(zone(181, 60) == -2);

  Button b; b.receive("on|Prendida"); CHECK(b.caption() == "Prendida");
  CHECK(b.press(1000)); CHECK(!b.press(1100)); CHECK(b.caption() == "Mandando...");
  b.receive("off|Apagada"); CHECK(b.caption() == "Mandando..."); b.result("ok", 2000); CHECK(b.caption() == "Apagada");
  b.press(3000); b.tick(17000); CHECK(b.notice == SENDING); b.tick(18100); CHECK(b.caption() == "No responde");
  b.tick(22200); CHECK(b.caption() == "Apagada");
  b.press(0); b.result("unsure", 10); CHECK(b.caption() == "Sin confirmar");
  b.receive("unavailable"); CHECK(b.state == "bad");
  // Without a connection a stale state is not shown as if it were current.
  Button w; w.receive("on|Prendida"); w.offline = true; Rgb fo, ti; button_colors(w, 0, fo, ti);
  CHECK(w.caption() == "Sin conexión"); CHECK(fo == OFF_GREY); w.offline = false; CHECK(w.caption() == "Prendida");

  // After 25 s unused it dozes off, and after 30 s the screen goes dark.
  CHECK(sleep_state(24900) == AWAKE); CHECK(sleep_state(25100) == DOZING_OFF); CHECK(sleep_state(30100) == SLEEPING);
  CHECK(scene(DOZING, 4900).left.h < 14); CHECK(scene(DOZING, 0).left.h > 70);
  CHECK(scene(WAKING, 0).left.h < 14); CHECK(scene(WAKING, 890).left.h == scene(LISTENING, 0).left.h);

  Canvas m;
  CHECK(paginate(m, "").size() == 1); CHECK(paginate(m, "Hola").front().front() == "Hola");
  std::string longish; for (int i = 0; i < 60; i++) longish += "canción número ";
  auto p = paginate(m, longish + "https://unaurlmuylarguísimaquenoentraenningúnrenglón.com.ar/ñandú/ñandú");
  std::string joined; CHECK(p.size() > 3);
  for (auto &pg : p) { CHECK(!pg.empty() && (int) pg.size() <= LINES);
    for (size_t i = 0; i < pg.size(); i++) { CHECK(m.width(REPLY, pg[i].c_str()) <= width_at(FIRST_LINE + LINE_HEIGHT * i, LINE_HEIGHT)); CHECK((pg[i][0] & 0xC0) != 0x80); joined += pg[i]; } }
  std::string expected = longish + "https://unaurlmuylarguísimaquenoentraenningúnrenglón.com.ar/ñandú/ñandú", q;
  for (char c : expected) if (c != ' ') q += c;
  std::string j2; for (char c : joined) if (c != ' ') j2 += c;
  CHECK(j2 == q);
  CHECK(page_at(p, 0) == 0); CHECK(page_at(p, 9999999) == p.size() - 1); CHECK(page_at({}, 5) == 0);

  struct { const char *n; Face c; uint32_t t; const char *s; } cases[] = {
    {"1-idle", IDLE, 500, "21:40"}, {"2-blink", IDLE, 3700, "21:40"}, {"3-listening", LISTENING, 400, "Te escucho"},
    {"4-thinking", THINKING, 800, "Pensando"}, {"5-replying", REPLYING, 260, "El agua hierve a 100 grados al nivel del mar. En la montaña, a un poco menos."},
    {"6-long", REPLYING, 100, "Lo escribió José Hernández en 1872. Es una de las obras más importantes de la literatura argentina y cuenta la vida de un gaucho perseguido por la justicia que huye al desierto."},
    {"7-error", ERROR, 0, "No te escuché"}, {"8-no-house", ERROR, 0, "Sin conexión con la casa"}, {"9-asleep", ASLEEP, 0, "21:40"},
    {"12-yawn", DOZING, 1300, ""}, {"13-nod", DOZING, 3000, "z z"}, {"14-almost", DOZING, 4800, "z z z"}, {"15-waking", WAKING, 150, "Te escucho"}, {"16-surprise", WAKING, 480, "Te escucho"}};
  for (auto &c : cases) { Canvas l; Renderer s; View v; v.face = c.c; v.t = c.t; v.text = c.s; s.draw(l, v); CHECK(l.outside == 0);
    l.painted = 0; s.draw(l, v); CHECK(l.painted == 0); l.save(folder, c.n); }
  for (int f = 0; f < 2; f++) { Canvas l; Renderer s; View v; v.page = P_BUTTONS; const char *e[] = {"on|Prendida", "on|Pedido: 24°", "off|Pedido: apagar", "off|En la base"};
    for (int i = 0; i < 4; i++) v.button[i].receive(e[i]);
    if (f) { v.button[0].result("bad", 0); v.button[2].press(0); v.button[3].result("unsure", 0); v.button[1].receive("bad|Sin señal"); }
    s.draw(l, v); CHECK(l.outside == 0); l.save(folder, f ? "11-notices" : "10-buttons"); }

  // Animating step by step must leave the same image as drawing from scratch: no leftovers.
  for (Face c : {IDLE, LISTENING, THINKING, REPLYING, ERROR, ASLEEP, DOZING, WAKING}) {
    Canvas l; Renderer s; View v; v.face = c; v.text = "hola"; long worst = 0;
    for (v.t = 0; v.t < 8000; v.t += 97) { l.painted = 0; l.x0 = 999; l.x1 = -1; s.draw(l, v);
      if (l.painted && (l.x0 != 0 || l.x1 != 359)) { printf("FAIL state %d: updates partial rows (%d to %d), which the panel shows striped\n", c, l.x0, l.x1); failures++; break; }
      if (v.t) worst = std::max(worst, l.painted);
      Canvas d; Renderer z; z.draw(d, v); if (d.px != l.px) { printf("FAIL leftovers in state %d t=%u\n", c, v.t); failures++; break; } }
    printf("state %d: up to %ld pixels per frame\n", c, worst); CHECK(worst < 16000);
  }
  // Going back from the buttons to the face and changing state leaves no leftovers either.
  { Canvas l; Renderer s; View v; v.text = "hola"; s.draw(l, v); v.page = P_BUTTONS; s.draw(l, v); v.page = P_FACE; v.face = LISTENING; s.draw(l, v);
    Canvas d; Renderer z; z.draw(d, v); CHECK(d.px == l.px); }
  // --- Device options ---
  auto payload_of = [](const std::string &o) { return o.substr(std::min(o.size(), o.find('|') + 1)); };
  auto house = [](View &v) { v.receive_state(LIGHT, "on|Prendida"); v.receive_state(AC, "on|Pedido: 26°"); v.receive_state(LIVING_AC, "off|Pedido: apagar"); v.receive_state(ROBOT, "off|En reposo");
    v.receive_options(LIGHT, "80|warm"); v.receive_options(AC, "26|cool|auto"); v.receive_options(LIVING_AC, "24|heat|low"); v.receive_options(ROBOT, "100|strong|high|0"); };
  { View v; house(v); v.page = P_BUTTONS; v.now = 1000;
    v.tap(270, 90); CHECK(v.page == P_DETAIL && v.which == AC && v.transition.kind == OPEN);
    v.tap(288, 142); v.now += 200; v.tap(288, 142); CHECK(v.local[AC].number == 28); CHECK(v.next_order(true) == ""); v.now += 1000;
    CHECK(payload_of(v.next_order(true)) == "ac|set|28,cool"); CHECK(v.next_order(true) == "");
    v.tap(104, 248); CHECK(v.page == P_PICKER && v.list == L_MODE); v.tap(180 + 121, 143); CHECK(v.page == P_DETAIL && v.local[AC].a == 1);
    CHECK(v.next_order(true) == "");  // waits for the previous answer
    v.receive_options(AC, "28|cool|auto"); CHECK(v.local[AC].a == 1);  // what is being requested is not overwritten
    v.result(AC, "ok"); CHECK(payload_of(v.next_order(true)) == "ac|set|28,heat"); v.receive_options(AC, "28|heat|auto"); v.result(AC, "ok"); CHECK(v.local[AC] == v.real[AC]);
    for (int i = 0; i < 20; i++) v.tap(288, 142);
    CHECK(v.local[AC].number == 30); v.now += 1000; CHECK(payload_of(v.next_order(true)) == "ac|set|30,heat"); v.result(AC, "bad"); CHECK(v.local[AC].number == 28); CHECK(v.notice("x") == "No responde");
    v.tap(180, 50); CHECK(v.page == P_BUTTONS && v.transition.kind == CLOSE); v.swipe(100); CHECK(v.page == P_FACE); }
  { View v; house(v); v.page = P_BUTTONS; CHECK(v.hold(90, 90)); CHECK(payload_of(v.next_order(true)) == "light|off|"); CHECK(v.hold(90, 90)); CHECK(v.queue.empty()); CHECK(!v.hold(180, 180));
    v.result(LIGHT, "ok"); v.which = LIGHT; v.page = P_DETAIL; v.receive_options(LIGHT, "43|blue"); CHECK(v.local[LIGHT].a == 4 && v.local[LIGHT].b == -1); v.tap(288, 142); CHECK(v.local[LIGHT].number == 50); v.now += 1000; CHECK(v.next_order(false) == ""); CHECK(v.button[LIGHT].caption() == "Sin conexión"); CHECK(v.local[LIGHT].number == 43);
    v.tap(72, 142); CHECK(v.local[LIGHT].number == 40); }
  { View v; house(v); v.which = ROBOT; v.page = P_DETAIL; v.tap(113, 177); CHECK(payload_of(v.next_order(true)) == "robot|clean|"); v.result(ROBOT, "blocked"); CHECK(v.notice("") == "Bloqueado" && !v.local[ROBOT].on);
    v.receive_options(ROBOT, "|||"); CHECK(v.local[ROBOT].number == 100); v.tap(128, 248); CHECK(v.list == L_SUCTION); v.tap(180, 180); CHECK(v.page == P_DETAIL); }

  // One tap on the face opens the menu, as a wave from the finger; swiping also moves as a wave.
  { View v; house(v); v.tap(120, 200); CHECK(v.page == P_BUTTONS && v.transition.kind == OPEN && v.transition.x == 120 && v.transition.y == 200); CHECK(v.queue.empty());
    v.tap(180, 180); CHECK(v.page == P_FACE && v.transition.kind == CLOSE); v.swipe(-100); CHECK(v.page == P_BUTTONS && v.transition.kind == OPEN); v.swipe(-100); CHECK(v.page == P_FACE && v.transition.kind == CLOSE); }

  // Review findings
  { View v; house(v); v.which = ROBOT; v.page = P_DETAIL; v.receive_state(ROBOT, "on|Limpiando");  // the last tap wins
    v.request(ROBOT, "clean", ""); v.next_order(true); v.request(ROBOT, "pause", ""); v.request(ROBOT, "clean", ""); v.request(ROBOT, "pause", ""); v.result(ROBOT, "ok");
    CHECK(payload_of(v.next_order(true)) == "robot|pause|"); v.result(ROBOT, "ok"); CHECK(v.next_order(true) == ""); }
  { View v; house(v); v.which = AC; v.page = P_DETAIL; v.tap(288, 142); v.tap(180, 248); v.tap(288, 142); v.now += 1000;  // plus, off, plus: stays on
    std::string u, o; for (int i = 0; i < 4; i++) { o = v.next_order(true); if (!o.empty()) u = payload_of(o); v.result(AC, "ok"); } CHECK(u == "ac|set|28,cool"); }
  { View v; house(v); v.which = LIVING_AC; v.page = P_DETAIL; v.receive_options(LIVING_AC, "22|heat|low"); v.receive_options(LIVING_AC, "22||low"); v.tap(180, 248);  // turns on with what is shown
    CHECK(payload_of(v.next_order(true)) == "living|set|22,heat"); v.result(LIVING_AC, "ok"); v.list = L_FAN; v.page = P_PICKER; v.tap(180, 57); CHECK(payload_of(v.next_order(true)) == "living|fan|auto,22,heat"); }
  { View v; house(v); v.receive_options(AC, "unavailable"); v.receive_options(AC, "None"); CHECK(v.local[AC].number == 26); }  // Home Assistant restarting
  { View v; house(v); v.which = LIGHT; v.page = P_PICKER; v.list = L_COLOR; v.tap(180, 46); v.next_order(true); v.result(LIGHT, "ok"); CHECK(v.local[LIGHT].a == 0);  // without flashing back to the old colour
    v.receive_state(LIGHT, "on|Prendida"); CHECK(v.local[LIGHT].a == 0); v.receive_options(LIGHT, "80|red"); CHECK(v.local[LIGHT].a == 0); v.now += 4000; v.tick(); CHECK(v.local[LIGHT] == v.real[LIGHT]); }
  { View v; house(v); v.request(AC, "off", ""); const std::string o = v.next_order(true); const int n = std::atoi(o.c_str()); CHECK(n > 0); v.result(AC, "ok", n - 1); CHECK(v.pending(AC)); v.result(AC, "ok", n); CHECK(!v.pending(AC)); }  // late answer to another request

  struct { const char *n; Page p; int c; List l; } screens[] = {{"20-ac", P_DETAIL, AC, L_MODE}, {"21-living-ac", P_DETAIL, LIVING_AC, L_MODE}, {"22-light", P_DETAIL, LIGHT, L_MODE}, {"23-robot", P_DETAIL, ROBOT, L_MODE},
    {"24-mode", P_PICKER, AC, L_MODE}, {"25-fan", P_PICKER, AC, L_FAN}, {"26-color", P_PICKER, LIGHT, L_COLOR}, {"27-white", P_PICKER, LIGHT, L_WHITE}, {"28-suction", P_PICKER, ROBOT, L_SUCTION}, {"29-water", P_PICKER, ROBOT, L_WATER}};
  for (auto &q : screens) { Canvas l; Renderer s; View v; house(v); if (q.l == L_COLOR) v.receive_options(LIGHT, "80|blue"); v.page = q.p; v.which = q.c; v.list = q.l;
    for (int i = 0; i < 60; i++) { v.now += 30; s.draw(l, v); }
    CHECK(l.outside == 0); CHECK(!s.animating()); l.painted = 0; s.draw(l, v); CHECK(l.painted == 0); l.save(folder, q.n);
    for (auto &e : v.build()) if (e.shape == ROUND) CHECK(face::length(e.x - C, e.y - C) + std::min(e.w, e.h) / 2.f + (e.w - e.h) / 2.f * 0.9f < (q.p == P_DETAIL ? 160 : 174)); }

  // Tour with transitions: at the end the screen equals drawing it from scratch, always in full rows.
  { Canvas l; Renderer s; View v; house(v); v.text = "21:40"; int shot = 40; long worst = 0;
    auto run = [&](const char *what, bool capture) { for (int i = 0; i < 70; i++) { v.now += 30; l.painted = 0; l.x0 = 999; l.x1 = -1; s.draw(l, v); if (i) worst = std::max(worst, l.painted);
        if (l.painted && (l.x0 != 0 || l.x1 != 359)) { printf("FAIL partial rows in %s\n", what); failures++; return; }
        if (capture && i == 5) { auto t = l.texts; l.texts.clear(); l.save(folder, (std::to_string(shot++) + "-step").c_str()); l.texts = t; } }
      CHECK(!s.animating()); Canvas d; Renderer z; View w = v; for (int i = 0; i < 70; i++) { w.now += 30; z.draw(d, w); }
      if (d.px != l.px) { int n = 0; for (size_t i = 0; i < d.px.size(); i += 3) n += !std::equal(&d.px[i], &d.px[i] + 3, &l.px[i]); printf("FAIL %d pixels differ in %s\n", n, what); failures++; } };
    run("face", false); v.swipe(-100); run("swipe to buttons", false); v.swipe(100); run("swipe to face", false); v.tap(120, 200); run("to buttons", true); v.tap(270, 90); run("open AC", true); v.tap(104, 248); run("pick mode", true); v.tap(301, 143); run("heat", true);
    v.tap(288, 142); run("raise", false); v.now += 2000; v.next_order(true); v.result(AC, "ok"); run("answer", false); v.tap(180, 50); run("go back", true); v.tap(90, 270); v.now += 60; s.draw(l, v); v.face = LISTENING; v.page = P_FACE; run("talk halfway", false);
    printf("tour: up to %ld pixels per frame\n", worst); }
  // Preparing a screen may take a while: the animation starts counting only afterwards.
  { Canvas l; Renderer s; View v; house(v); v.page = P_BUTTONS; s.draw(l, v); v.now = 1000; v.tap(270, 90); s.draw(l, v);
    v.now = 1250; l.painted = 0; s.draw(l, v); CHECK(l.painted < 3000); int n = 0; while (s.animating() && n < 99) { v.now += 30; s.draw(l, v); n++; } CHECK(n > 8); }
  puts(failures ? "FAILURES" : "OK screen");
  return failures != 0;
}
