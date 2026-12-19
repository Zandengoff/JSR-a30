#!/bin/sh
# Build the A30PORTS release folder and zip. Game files are never packaged.
set -eu
HERE="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
PORT="$(CDPATH= cd -- "$HERE/.." && pwd)"
ROOT="$(CDPATH= cd -- "$PORT/../.." && pwd)"
NAME="Jet Set Radio"
OUT="$PORT/dist/$NAME"
BIN="${JSR_A30_BIN:-$PORT/build/a30/jsr_a30}"
SETUP_BIN="${JSR_SETUP_BIN:-$PORT/build/a30/jsrsetup}"

[ -x "$BIN" ] || { echo "missing $BIN; run port/miyooa30/build.sh first" >&2; exit 2; }
[ -x "$SETUP_BIN" ] || { echo "missing $SETUP_BIN; run port/miyooa30/build.sh first" >&2; exit 2; }
mkdir -p "$OUT"
cp "$BIN" "$OUT/jsr_a30"
cp "$SETUP_BIN" "$OUT/jsrsetup"
cp "$PORT/launcher/Jet Set Radio.sh" "$PORT/dist/Jet Set Radio.sh"
cp "$ROOT/README.md" "$OUT/README.md"
cp "$ROOT/NOTICE.md" "$OUT/NOTICE.md"
chmod +x "$OUT/jsr_a30" "$OUT/jsrsetup" "$PORT/dist/Jet Set Radio.sh"

if command -v zip >/dev/null 2>&1; then
  rm -f "$PORT/dist/Jet-Set-Radio-A30.zip"
  (cd "$PORT/dist" && zip -qr -n .apk:.obb "Jet-Set-Radio-A30.zip" \
      "Jet Set Radio.sh" "$NAME" -x '*.apk' '*.obb' '*.log' '*.zip')
  echo "packaged: $PORT/dist/Jet-Set-Radio-A30.zip"
else
  echo "packaged: $PORT/dist/Jet Set Radio.sh -> $OUT (zip not installed)"
fi
