#!/bin/sh
# Jet Set Radio -- Miyoo A30 (spruceOS) launcher.
#
# Layout, both items in /mnt/SDCARD/Roms/A30PORTS/:
#   Jet Set Radio.sh
#   Jet Set Radio/
#     jsr_a30
#     libjetsetradio.so          (from your own Android APK)
#     data/files/DATA/           (unpacked from your own OBB)
#     data/files/CUSTOM/
#     data/files/SAVE/           (created by the game)
#
# First run needs your own:
#   *.apk  (Jet Set Radio 1.07, com.sega.jetsetradio, armeabi-v7a)
#   *.obb  (main.7.com.sega.jetsetradio.obb)
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
GAMEDIR="$ROOT/Jet Set Radio"
cd "$GAMEDIR" || exit 1

LOG="${JSR_LOG:-/tmp/jsr.log}"
[ -f "$LOG" ] && mv -f "$LOG" "$LOG.prev"
: > "$LOG"
exec >>"$LOG" 2>&1

say() {
    echo "$*"
    echo "$*" >/dev/tty1 2>/dev/null || true
}
fail() {
    say ""
    say "Jet Set Radio -- $*"
    say "See $LOG"
    sleep 10
    exit 1
}

echo "=== launcher start: $(date) ==="
echo "pwd=$(pwd)"
echo "jsr_a30: $(ls -l ./jsr_a30 2>/dev/null)"

# Menu icon: prefer a prepared PNG beside the launcher; otherwise the game
# crops the original Jet Set Radio wordmark from the OBB on first start.
ICON_SRC="$ROOT/Jet Set Radio.png"
ICON_DST="$ROOT/Imgs/Jet Set Radio.png"
if [ ! -s "$ICON_DST" ] && [ -s "$ICON_SRC" ]; then
    mkdir -p "$ROOT/Imgs"
    cp -f "$ICON_SRC" "$ICON_DST"
fi

# ── Runtime environment ───────────────────────────────────────────────────
export HOME="$GAMEDIR"
export JSR_DIR="$GAMEDIR"
export JSR_LOG="$LOG"
export LD_LIBRARY_PATH="$GAMEDIR:/usr/miyoo/lib:/usr/miyoo/lib/sdl2:/usr/lib:${LD_LIBRARY_PATH:-}"
export SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-mali}"
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-alsa,dsp}"
export MALLOC_ARENA_MAX="${MALLOC_ARENA_MAX:-2}"
export A30_ROTATE="${A30_ROTATE:-90}"
export A30_DEPTH24="${A30_DEPTH24:-1}"
# Model LOD and shadow/object draw distances (world units).
export JSR_LOD_DIST="${JSR_LOD_DIST:-1000}"
export JSR_DRAW_DIST="${JSR_DRAW_DIST:-3000}"
# Keep the engine's shadow path enabled/stable (it otherwise toggles off).
export JSR_SHADOWS="${JSR_SHADOWS:-0}"

for d in /usr/lib /usr/miyoo/lib /usr/miyoo/lib/sdl2; do
    [ -z "${SDL_VIDEO_GL_DRIVER:-}" ] && [ -e "$d/libGLESv2.so" ] && export SDL_VIDEO_GL_DRIVER="$d/libGLESv2.so"
    [ -z "${SDL_VIDEO_EGL_DRIVER:-}" ] && [ -e "$d/libEGL.so" ] && export SDL_VIDEO_EGL_DRIVER="$d/libEGL.so"
done

# ── First-run data extraction ─────────────────────────────────────────────
if [ ! -f data/files/DATA/PVR/FAT.DAT ] || [ ! -d data/files/CUSTOM ]; then
    OBB="$(ls -1 ./*.obb 2>/dev/null | head -1)"
    APK="$(ls -1 ./*.apk 2>/dev/null | head -1)"
    [ -n "$OBB" ] || fail "missing the game OBB (main.7.com.sega.jetsetradio.obb)"
    [ -n "$APK" ] || fail "missing the game APK (Jet Set Radio 1.07)"

    FREE_KB=$(df -k . | awk 'NR==2 {print $4}')
    if [ -n "$FREE_KB" ] && [ "$FREE_KB" -lt 2000000 ]; then
        fail "not enough free space: need about 2.0 GB for the OBB and extracted data"
    fi

    # The firmware has no usable unzip, so setup performs the extraction with
    # its own streaming ZIP reader and draws progress from the game's art.
    say "Jet Set Radio -- first-run setup"
    say "Extracting the OBB (about 598 MB archive, 1.2 GB extracted)."
    say "This takes several minutes. Do NOT power off."
    [ -x ./jsrsetup ] || fail "jsrsetup is missing from the port folder"
    JSR_SETUP_OBB="$OBB" JSR_SETUP_APK="$APK" ./jsrsetup || \
        fail "setup failed; check free space and the APK/OBB version"

    [ -f data/files/DATA/PVR/FAT.DAT ] || fail "OBB did not produce DATA/PVR/FAT.DAT (wrong OBB?)"
    [ -d data/files/CUSTOM ] || fail "OBB did not produce CUSTOM/"
    [ -f libjetsetradio.so ] || fail "APK did not contain lib/armeabi-v7a/libjetsetradio.so"

    rm -f "$OBB" "$APK"
    say "Setup complete."
fi

# A pre-extracted data tree can be copied from a PC; in that case no extractor
# is needed, but the library must be present too.
if [ ! -f libjetsetradio.so ]; then
    fail "libjetsetradio.so is missing; copy it from the APK's lib/armeabi-v7a/"
fi

# Keep the stock stick daemon in analog mode for a single-stick game.
killall -q -USR1 joystickinput 2>/dev/null || true

say "Starting Jet Set Radio..."
[ -x ./jsr_a30 ] || chmod +x ./jsr_a30 2>/dev/null || true
echo "=== game starting: $(date) ==="
./jsr_a30
ret=$?
echo "=== game exited: $(date) status=$ret ==="
[ "$ret" -ge 128 ] && echo "=== terminated by signal $((ret - 128)) ==="
sync
killall -q -USR1 joystickinput 2>/dev/null || true
exit "$ret"
