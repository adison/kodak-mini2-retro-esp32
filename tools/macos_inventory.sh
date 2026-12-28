#!/bin/bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUTDIR="$ROOT/captures/inventory"
mkdir -p "$OUTDIR"
STAMP="$(date '+%Y%m%d-%H%M%S')"
OUT="$OUTDIR/macos-inventory-$STAMP.txt"

{
  echo "=== Timestamp ==="
  date
  echo
  echo "=== macOS ==="
  sw_vers
  echo
  echo "=== Hardware ==="
  system_profiler SPHardwareDataType
  echo
  echo "=== Bluetooth ==="
  system_profiler SPBluetoothDataType
  echo
  echo "=== Network interfaces ==="
  networksetup -listallhardwareports
} > "$OUT"

echo "Saved: $OUT"
shasum -a 256 "$OUT"
