# A30 device test checklist

Use this checklist after building or changing the port. Run host-side gates
first; then deploy to the A30 and verify on hardware.

## 1. Host-side gates

From the repository root:

```sh
sh port/miyooa30/build.sh
sh port/miyooa30/scripts/check-a30.sh
```

`check-a30.sh` must report both binaries as ARM ELF32 with a glibc floor no
higher than 2.23, no `libstdc++` dependency and no absolute build paths in
`DT_NEEDED`.

Optional loader check with your own `libjetsetradio.so` in a directory:

```sh
sh port/miyooa30/scripts/load-only.sh /path/to/game-dir
```

It runs inside `a30-toolchain:latest` under QEMU and must finish with
`imported symbols left unresolved: 0` and `LOAD_ONLY OK`. If you want to check
the import table against a library directly:

```sh
sh port/miyooa30/scripts/check-imports.sh /path/to/libjetsetradio.so
```

## 2. Package and copy to the device

```sh
sh port/miyooa30/scripts/package-a30.sh
```

The release zip is `port/miyooa30/dist/Jet-Set-Radio-A30.zip`. It contains no
APK or OBB. Extract it into `/mnt/SDCARD/Roms/A30PORTS/`:

```text
A30PORTS/
  Jet Set Radio.sh
  Jet Set Radio/
    jsr_a30
    jsrsetup
```

Put your own Jet Set Radio Android 1.07 APK and OBB in `Jet Set Radio/`.
Confirm the card has about 2.0 GB free before the first run.

## 3. First boot and setup screen

Launch **Jet Set Radio** from **Games → Ports**. On a fresh installation the
setup screen must appear rotated correctly, showing the game's graffiti mural
and wordmark from your OBB.

Watch `/tmp/jsr.log` (RAM-backed, never on the SD card) for:

- `[memory] reserved 0x20000000...`
- `[gl] ... OpenGL ES 2.0 ...` / Mali-400 context lines
- `a30_present: ... 640x480 ... 480x640 ... depth24+stencil8` (or the
  depth16 fallback)
- `[boot] init found ...`
- `[boot] engine up 640x480; locked30=1`
- audio device opened at 44.1 kHz
- first frame / splash

Allow the setup screen to finish without powering off. It must create
`data/files/DATA/PVR/FAT.DAT`, `data/files/CUSTOM/` and
`libjetsetradio.so`, then verify them before removing the APK/OBB. Expect
several minutes and roughly 1.2 GB extracted.

If setup fails, check free space and that the APK/OBB are from Jet Set Radio
Android 1.07. Keep a backup of your game files; you can also pre-extract on a
PC as described in the root `README.md`.

## 4. Troubleshooting boot

If the screen is black after `jsr_a30` starts:

1. Add `A30_PRESENT_DEBUG=1` to the launcher and inspect FBO status/pixel
   output in `/tmp/jsr.log`.
2. Try `A30_ROTATE=270`, `A30_FLIP_X=1`, `A30_FLIP_Y=1` or
   `A30_FILTER=nearest`.
3. Try `A30_DEPTH24=0` to force the depth16 fallback.
4. Try `JSR_LIBRARY=libjetsetradio-nn.so` if your APK contains the alternate
   build.
5. If the pad does nothing, set `A30_KEYBOARD=1` and check for
   `[input] game controller`/`joystick` lines in `/tmp/jsr.log`.

## 5. Gameplay checks

- Menu navigation with the D-pad; confirm/cancel with physical B/A.
- Movement with the left stick; tap **X** to centre the camera; confirm there
  is no manual camera-look control.
- Jump, dash, graffiti/spray, pause and exit.
- Save and load: writes must go under the game's `data/files/` folder.
- Tutorial 2 shadow-batch crash guard (empty shadow batch does not crash).
- Audio: music, DJ/voice streams and one-shot effects; no persistent
  underruns; stopping looping effects clears them.
- Draw distance/LOD/shadow settings load from the launcher and can be
  overridden.
- Performance and memory in a busy stage; FPS state is available at
  `/dev/shm/jsr_fps` only, not in `/tmp/jsr.log`.
- The vendor "More Games" title-menu entry is absent.
- The Android `Heritage` bonus clip is skipped; story cutscenes render.

## 6. Report an issue

Include the build/commit, device firmware version, steps to reproduce and the
relevant portion of `/tmp/jsr.log`. Do **not** attach APKs, OBBs, game
libraries, extracted game data or private saves.
