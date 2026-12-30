"""Builds docs/img/poppy.svg, the animated face in the README, by sampling the face the board really draws.

Usage: python3 docs/face_svg.py
"""
import json, pathlib, subprocess, tempfile

here = pathlib.Path(__file__).resolve().parent
FPS = 20
# (face, start inside its own animation, duration), in ms. It ends as it starts, so it loops without a jump.
SCRIPT = [("IDLE", 2400, 2600), ("DOZING", 0, 5000), ("DOZING", 5000, 900), ("WAKING", 0, 900), ("LISTENING", 900, 2100), ("THINKING", 0, 2900), ("IDLE", 0, 2400)]
SAMPLER = """
#include "%s/firmware/face.h"
#include <cstdio>
int main() {
  using namespace face;
  struct { Face f; int from, ms; } script[] = {%s};
  for (auto &p : script) for (int t = 0; t < p.ms; t += %d) {
    const Scene s = scene(p.f, p.from + t);
    printf("[%%d,%%d,%%d,%%d,%%d,%%d,%%d,%%d,%%d,%%d,%%d,%%d,%%d]\\n", (int) p.f, s.left.cx, s.right.cx, s.left.cy, s.left.w, s.left.h, s.mouth.cx, s.mouth.cy, s.mouth.w, s.mouth.top, s.mouth.bottom, s.ring.thickness, s.ring.angle);
  }
}
"""
with tempfile.TemporaryDirectory() as d:
    src = pathlib.Path(d) / "s.cpp"
    src.write_text(SAMPLER % (here.parent, ", ".join("{%s, %d, %d}" % p for p in SCRIPT), 1000 // FPS))
    subprocess.run(["g++", "-std=c++20", "-o", f"{d}/s", src], check=True)
    rows = [json.loads(l) for l in subprocess.check_output([f"{d}/s"], text=True).splitlines()]

IDLE, LISTENING, THINKING, DOZING, WAKING = 0, 1, 2, 6, 7
# The board changes state at once; here the features glide for 200 ms.
smooth = [list(map(float, r)) for r in rows]
for i in range(1, len(rows)):
    if rows[i][0] != rows[i - 1][0] and rows[i][0] != WAKING:
        for k in range(4):
            if i + k < len(rows):
                a = (k + 1) / 5
                for j in range(1, 11):
                    smooth[i + k][j] = rows[i - 1][j] * (1 - a) + rows[i + k][j] * a
smooth.append(smooth[0])
rows.append(rows[0])
seconds = (len(rows) - 1) / FPS


def num(x):
    return f"{x:.1f}".rstrip("0").rstrip(".")


def anim(name, values, mode=""):
    values = [v if isinstance(v, str) else num(v) for v in values]
    if len(set(values)) == 1:
        return ""
    # Only the points where the pace changes.
    keep = [i for i in range(len(values)) if i in (0, len(values) - 1) or not values[i - 1] == values[i] == values[i + 1]]
    times = ";".join(f"{i / (len(values) - 1):.4f}".rstrip("0").rstrip(".") for i in keep)
    return f'<animate attributeName="{name}" dur="{num(seconds)}s" repeatCount="indefinite"{mode} keyTimes="{times}" values="{";".join(values[i] for i in keep)}"/>'


def mouth(r):
    x, y, w, top, bottom = r[6:11]
    return f"M{num(x - w)} {num(y)}Q{num(x)} {num(y + 2 * top)} {num(x + w)} {num(y)}Q{num(x)} {num(y + 2 * bottom)} {num(x - w)} {num(y)}Z"


def eye(cx):
    x, y, w, h = ([r[cx] - r[4] / 2 for r in smooth], [r[3] - r[5] / 2 for r in smooth], [r[4] for r in smooth], [r[5] for r in smooth])
    rx = [min(a, b) / 2 for a, b in zip(w, h)]
    parts = {"x": x, "y": y, "width": w, "height": h, "rx": rx}
    return "<rect " + " ".join(f'{k}="{num(v[0])}"' for k, v in parts.items()) + ">" + "".join(anim(k, v) for k, v in parts.items()) + "</rect>"


on = lambda *faces: ["1" if r[0] in faces else "0" for r in rows]
DISCRETE = ' calcMode="discrete"'
thick = [r[11] if r[0] in (LISTENING, WAKING) else 12 for r in rows]
turn = [r[12] if r[0] == THINKING else 0 for r in rows]
for i in range(1, len(turn)):  # keep turning the same way past 360
    if rows[i][0] == THINKING == rows[i - 1][0]:
        while turn[i] < turn[i - 1]:
            turn[i] += 360
first = next(i for i, r in enumerate(rows) if r[0] == DOZING)
z = lambda ms, n: ["1" if r[0] == DOZING and (i - first) / FPS * 1000 >= ms else "0" for i, r in enumerate(rows)]
zs = "".join(f'<path d="M{x} {y}h{s}l-{s} {s}h{s}" stroke="#7F919B" stroke-width="4.5" fill="none" stroke-linecap="round" stroke-linejoin="round" opacity="0">{anim("opacity", z(ms, 0), DISCRETE)}</path>'
             for x, y, s, ms in ((150, 262, 13, 2400), (173, 260, 15, 3200), (198, 257, 18, 4000)))
arc = 2 * 3.14159265 * 173
times = ";".join(f"{i / (len(turn) - 1):.4f}" for i in range(len(turn)))
svg = f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="-14 -14 388 388" role="img" aria-label="Poppy">
<circle cx="180" cy="180" r="192" fill="#23282C"/><circle cx="180" cy="180" r="180"/>
<circle cx="180" cy="180" r="170" fill="none" stroke="#00DC78" stroke-width="12" opacity="0">{anim("opacity", on(LISTENING, WAKING), DISCRETE)}{anim("stroke-width", thick)}{anim("r", [178 - t / 2 for t in thick])}</circle>
<g opacity="0">{anim("opacity", on(THINKING), DISCRETE)}<circle cx="180" cy="180" r="173" fill="none" stroke="#FFC800" stroke-width="10" stroke-dasharray="{num(arc * 98 / 360)} {num(arc)}"><animateTransform attributeName="transform" type="rotate" dur="{num(seconds)}s" repeatCount="indefinite" keyTimes="{times}" values="{";".join(f"{num(t - 49)} 180 180" for t in turn)}"/></circle></g>
<g transform="translate(0 16)" fill="#EAF6FF">{eye(1)}{eye(2)}<path d="{mouth(smooth[0])}" stroke="#EAF6FF" stroke-width="10" stroke-linecap="round" stroke-linejoin="round">{anim("d", [mouth(r) for r in smooth])}</path>{zs}</g>
</svg>
'''
(here / "img/poppy.svg").write_text(svg)
import re
(here / "img/poppy-still.svg").write_text(re.sub(r"<animate(Transform)?\b[^>]*/>", "", svg))
print(f"{seconds:.1f} s, {len(svg) / 1024:.0f} KB")
