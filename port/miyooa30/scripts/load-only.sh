#!/bin/sh
# Host-side loader smoke test under qemu-arm. Requires the user's own
# libjetsetradio.so in the directory given.
set -eu
HERE="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
PORT="$(CDPATH= cd -- "$HERE/.." && pwd)"
GAME_DIR="${1:-${JSR_GAME_DIR:-}}"
BIN="${JSR_A30_BIN:-$PORT/build/a30/jsr_a30}"

if [ -z "$GAME_DIR" ] || [ ! -f "$GAME_DIR/libjetsetradio.so" ]; then
    echo "usage: $0 /path/to/folder-containing-libjetsetradio.so" >&2
    exit 2
fi
[ -x "$BIN" ] || { echo "missing $BIN; run port/miyooa30/build.sh" >&2; exit 2; }

exec docker run --rm \
  -v "$GAME_DIR":/game:ro \
  -v "$BIN":/jsr_a30:ro \
  -e JSR_LOAD_ONLY_JNI \
  -e JSR_LOAD_ONLY_NOINIT \
  a30-toolchain:latest bash -lc '
    export JSR_DIR=/game JSR_LOAD_ONLY=1 JSR_LOG=/tmp/jsr-load.log
    export JSR_LOAD_ONLY_JNI="${JSR_LOAD_ONLY_JNI:-1}"
    export LD_LIBRARY_PATH=/workspace/miyooa30/usr/lib:/workspace/miyooa30/usr/miyoo/lib
    qemu-arm-static -L /opt/a30sysroot /jsr_a30
    rc=$?
    echo "--- log ---"
    cat /tmp/jsr-load.log 2>/dev/null || true
    exit $rc
  '
