"""Tests the drawing on the PC and builds a sheet with every state. Usage: .venv/bin/python tests/screen.py [output.png]"""
import pathlib, subprocess, sys, tempfile
from PIL import Image, ImageDraw, ImageFont

root = pathlib.Path(__file__).resolve().parent.parent
ttf = next((root / "firmware/.esphome").rglob("Figtree@600*.ttf"), None) or next((root / "firmware/.esphome").rglob("Figtree@*.ttf"))
SIZES = [36, 56, 28, 24, 24, 16, 82]
with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d)
    subprocess.run(["g++", "-std=c++20", "-O2", "-Wall", "-o", d / "p", root / "tests/screen_test.cpp"], check=True)
    r = subprocess.run([d / "p", d])
    shots = []
    for f in sorted(d.glob("*.ppm"), key=lambda p: int(p.stem.split("-")[0])):
        im = Image.open(f).convert("RGB")
        pen = ImageDraw.Draw(im)
        for l in f.with_suffix(".txt").read_text().splitlines():
            x, y, n, k, s = l.split("\t")
            font = ImageFont.truetype(str(ttf), SIZES[int(n)])
            pen.text((int(x), int(y)), s, font=font, fill=tuple(map(int, k.split(","))), anchor="mm")
        mask = Image.new("L", im.size); ImageDraw.Draw(mask).ellipse((0, 0, 359, 359), fill=255)
        shots.append(Image.composite(im, Image.new("RGB", im.size, (150, 160, 166)), mask))
    if len(sys.argv) > 1:
        col = 4; sheet = Image.new("RGB", (col * 370, -(-len(shots) // col) * 370), (150, 160, 166))
        for i, im in enumerate(shots): sheet.paste(im, (i % col * 370 + 5, i // col * 370 + 5))
        sheet.save(sys.argv[1])
sys.exit(r.returncode)
