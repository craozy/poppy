#!/usr/bin/env bash
# Reboots the board N times and counts boots with errors. Usage: boots.sh [N]
# At most 8: after 10 boots of less than 1 minute ESPHome enters safe mode.
# After using it, leave the board on for over 1 minute to clear that count.
cd "$(dirname "$0")/.." || exit 1
n=${1:-8}; bad=0
[ "$n" -le 8 ] || [ -n "$NO_LIMIT" ] || { echo "8 at most (safe mode)"; exit 2; }
for i in $(seq "$n"); do
  r=$(.venv/bin/python tests/read_serial.py 1.8)
  e=$(grep -E '\[E\]' <<<"$r" | sed 's/^ *//' | cut -c1-130)
  grep -q 'setup() finished' <<<"$r" || e="$e (did not finish booting)"
  [ -n "$e" ] && { bad=$((bad+1)); echo "boot $i:"; echo "$e"; }
done
echo "with errors: $bad of $n"
[ "$bad" -eq 0 ]
