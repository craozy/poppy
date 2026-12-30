#!/usr/bin/env bash
# Validates the variants in parallel. Usage: tests/validate.sh [config|compile] [variant...]
cd "$(dirname "$0")/.." || exit 1
mode=${1:-config}; shift
[ $# -gt 0 ] || set -- v1 v1-2 v2
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
declare -A pid; failures=0
for v in "$@"; do
  # Separate data per variant: otherwise "esphome upload" would flash the last one built here.
  ESPHOME_DATA_DIR="$PWD/firmware/.esphome/validate/$v" \
    .venv/bin/esphome -s board "$v" "$mode" firmware/poppy.yaml > "$tmp/$v" 2>&1 & pid[$v]=$!
done
for v in "$@"; do
  if wait "${pid[$v]}"; then echo "OK    $v"
  else echo "FAIL  $v"; tail -25 "$tmp/$v" | cut -c1-400; failures=1; fi
done
exit $failures
