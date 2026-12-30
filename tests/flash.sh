#!/usr/bin/env bash
# Builds and flashes the poppy.yaml variant and checks in the log that it is the right one.
# Usage: flash.sh [file.yaml]   (board over USB)
cd "$(dirname "$0")/.." || exit 1
f=firmware/${1:-poppy.yaml}; log=$(mktemp); trap 'rm -f "$log"' EXIT
expected=$(.venv/bin/esphome config "$f" 2>/dev/null | sed -n 's/^ *model: *//p' | head -1)
.venv/bin/esphome compile "$f" > "$log" 2>&1 || { tail -20 "$log"; exit 1; }
.venv/bin/esphome upload "$f" --device /dev/ttyACM0 > "$log" 2>&1 || { tail -5 "$log"; exit 1; }
.venv/bin/python tests/read_serial.py 3 > "$log"
real=$(sed -n 's/^.*Model: *//p' "$log" | head -1)
echo "expected screen $expected, on the board $real"
grep -E '\[E\]' "$log"
[ -n "$real" ] && [ "$expected" = "$real" ]
