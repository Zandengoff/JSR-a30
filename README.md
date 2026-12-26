# Jet Set Radio — Miyoo A30

A native Miyoo A30 port of *Jet Set Radio* built around the game's own Android
ARMv7 library. The original engine runs directly on Linux ARMv7: this is not an
Android emulator and not a rewrite of the game.

This is an unofficial community port. It is not affiliated with, endorsed by,
or supported by SEGA, Smilebit, or Nintendo.

> [!IMPORTANT]
> **AI Disclosure — this is a heavily AI-assisted port.**
>
> The A30 platform integration, build system and toolchain plumbing, Android
> runtime shims, setup screen, port-specific C code, and this documentation
> were produced largely with AI coding agents under human direction, review,
> and hardware testing.
>
> AI-generated code can be incorrect, insecure, incomplete, or incompatible
> with your device or setup. Treat this port as experimental. The human
> maintainer is responsible for what is published here, but no warranty of any
> kind is provided. Review the code before relying on it.
>
> This project is **not** endorsed by, affiliated with, or supported by SEGA,
> Smilebit, or Nintendo. If you are not comfortable with AI-generated code,
> do not use this port.

> [!IMPORTANT]
> **No game code, APK, OBB or commercial assets are included in this
> repository.** You must supply your own legally obtained Jet Set Radio
> Android 1.07 APK and OBB.
>
> This repository also preserves third-party provenance and does not assign a
> new project-wide license. Read [NOTICE.md](NOTICE.md) before redistributing
> anything from it.

## What this is

- A standalone ARMv7 Linux host around the Android 1.07
  `libjetsetradio.so` (`com.sega.jetsetradio`, `armeabi-v7a`).
- Targets the **Miyoo A30** (Allwinner A33, Mali-400 MP, 480×640 panel,
  glibc 2.23 / Linux 3.4, BusyBox + spruceOS).
- Uses SDL2's `mali` backend for a 640×480 OpenGL ES 2.0 game framebuffer,
  rotated into the A30's portrait panel.
- Keeps the game's data on the SD card and creates no game assets of its own.
- Related Switch port: [lemasterxar5/jet-set-radio-nx](https://github.com/lemasterxar5/jet-set-radio-nx).

## A30 port features

- Native 32-bit ARM ELF host with a soft-float/Android import bridge for the
  game's `armeabi-v7a` library.
- 640×480 virtual framebuffer rotated into the 480×640 panel, with orientation
  and flip overrides.
- Working depth/stencil attachment on the Mali-400, including a separate
  renderbuffer fallback when the packed depth-stencil attachment is rejected.
- On-device first-run **setup screen** that extracts the OBB and the game
  library from your APK, with progress and failure screens. It draws its
  background and wordmark from the user's own OBB in RAM; no artwork is stored
  in this repository.
- Accurately paced 30 Hz presentation for every screen (load, title, menus,
  cutscenes and gameplay).
- Gameplay audio through SDL2/ALSA: engine OGG streams plus host-decoded SOSB
  one-shot effects.
- A30 controller mapping with movement on the single analog stick, camera
  centre on **X**, and no manual camera-look control.
- Optional draw-distance, LOD and shadow-stability patches exposed through
  launcher environment variables.
- Runtime-generated spruceOS menu artwork (`Imgs/Jet Set Radio.png` and `.qoi`)
  cropped from the game's original wordmark.
- Vendor "More Games" menu item removed by a small 1.07 code patch.
- No SD-card debug logging: the log lives at `/tmp/jsr.log` and FPS state at
  `/dev/shm/jsr_fps` (falling back to `/tmp/jsr_fps`).

Technical notes and verified results: [`docs/A30.md`](docs/A30.md).

## Install

### Game file requirements

| | |
| --- | --- |
| Game | Jet Set Radio (Android) |
| Version | 1.07 / 1.0.7, versionCode `7` |
| Package | `com.sega.jetsetradio` |
| ABI | `armeabi-v7a` |
| Game library | `lib/armeabi-v7a/libjetsetradio.so` inside the APK |
| Expansion | `main.7.com.sega.jetsetradio.obb` (598 MB; about 1.2 GB extracted) |
| Device | Miyoo A30 / spruceOS (ARMv7, glibc 2.23, Mali-400) |
| Free space | About 2.0 GB at the start of first-run setup |

Other game versions are not supported; the port's hooks and patches target
the Android 1.07 build.

### Steps

1. Extract `Jet-Set-Radio-A30.zip` from this repository's
   [Releases](https://github.com/Zandengoff/JSR-a30/releases) page into
   `/mnt/SDCARD/Roms/A30PORTS/`. The package contains only the port and its
   launcher, no game files.
2. Put your own `*.apk` and `*.obb` inside the `Jet Set Radio/` folder.
3. Launch **Jet Set Radio** from **Games → Ports**.

Expected layout before the first run:

```text
A30PORTS/
  Jet Set Radio.sh
  Jet Set Radio/
    jsr_a30
    jsrsetup
    yourown.apk                      # supplied by you, not included
    main.7.com.sega.jetsetradio.obb  # supplied by you, not included
```

On first run the launcher starts `jsrsetup`, which reads the OBB and APK
directly with its own ZIP reader (the A30 firmware has no usable `unzip`). It
extracts:

```text
Jet Set Radio/
  libjetsetradio.so                  # extracted from your APK
  data/files/                        # extracted OBB data
    CUSTOM/
    DATA/
    ...
```

The setup screen verifies the extracted tree and library before deleting your
APK and OBB. Expect roughly two to three minutes and about 2.0 GB of free
space; do not power off during extraction. Keep a backup of your APK/OBB if
you may need to reinstall.

If you prefer to pre-extract on a PC, do that instead of the first-run setup:

```sh
cd "Jet Set Radio"
mkdir -p data/files
unzip -o main.7.com.sega.jetsetradio.obb -d data/files
unzip -jo yourown.apk 'lib/armeabi-v7a/libjetsetradio.so' -d .
```

With a complete `data/files/DATA/PVR/FAT.DAT`, `data/files/CUSTOM/` and
`libjetsetradio.so` present, the launcher starts the game directly.

## Controls

The port uses a single-stick, MOGA-style A30 layout:

| A30 control | Game action |
| --- | --- |
| Left stick | Move |
| D-pad | Menu navigation / digital direction |
| B (bottom) | Jump / confirm |
| A (right) | Back / cancel |
| X (top) | Camera centre |
| Y (left) | Dash |
| L1 / L2 (rear) | Graffiti / spray |
| R1 / R2 (rear) | Dash |
| Start | Pause |
| Select | Android Back |
| Home / Esc | Exit |

The stick is movement only; there is no manual camera-look control. Tap **X**
to centre the camera. If the picture orientation is wrong, set
`A30_ROTATE=90|0|180|270`, `A30_FLIP_X=1` or `A30_FLIP_Y=1` in the launcher.
Set `A30_DEPTH24=0` to fall back to a 16-bit depth buffer if the Mali driver
rejects the 24-bit attachment.

## Audio

Background music, DJ talk and voice clips use the engine's OGG streams
through an SDL2 audio device. The engine's SOSB one-shot path is not usable on
this port, so skate, grind, jump and spray effects are decoded from the
original SOSB banks and mixed by the host (`jsr_osb.c`). Stopping a voice
through the engine's `sdShotStop` clears the matching host mixer voice.

## Draw distance and shadows

The launcher sets these defaults, all of which can be overridden:

| Variable | Default | Effect |
| --- | --- | --- |
| `JSR_LOD_DIST` | `1000` | Patches the full 46-entry per-block `mip_model_distance` LOD table and the `ball_clip_far` far-clip table. |
| `JSR_DRAW_DIST` | `3000` | Extends road/billboard/object/shadow texture mip distances. |
| `JSR_SHADOWS` | `0` | Keeps `shadowsDisabled` pinned off (0), keeping the engine's shadow path enabled and stable instead of letting it toggle and pop. |

## FPS and timing

Every screen is paced by the same 30 Hz host clock: load, title, menus,
cutscenes and gameplay. The port reports about 30 FPS in gameplay, stable
after removing `glFinish` from the present path.

FPS is diagnostic state, not an on-screen counter. It is written only to RAM
at `/dev/shm/jsr_fps` (or `/tmp/jsr_fps` if `/dev/shm` is absent); nothing is
written to the SD card or `/tmp/jsr.log` for FPS. Set `JSR_FPS=0` to disable
it.

## First-run artwork and menus

On first launch the port crops the original green/yellow Jet Set Radio
wordmark from `data/files/CUSTOM/upsell.png`, keys out the panel background,
trims the panel border and writes `../Imgs/Jet Set Radio.png` and `.qoi` for
the spruceOS Ports list. Artwork from older builds is replaced. No unzip is
needed on the device, and no menu artwork is stored in this project.

The first-run setup screen uses the same wordmark and the game's
`CUSTOM/BACKGROUND1.PNG` graffiti mural, decoded directly from your OBB in
RAM. The vendor's "More Games" title-menu item is removed by a small 1.07 code
patch (`MainMenu` action 10 is never inserted).

## Video

The Android `Heritage` bonus clip is skipped: the host intercepts the
`playVideo` request and calls `videoEnd` on the next frame. Engine-rendered
story cutscenes are unaffected.

## Build from source

The port builds inside the shared `a30-toolchain:latest` Docker image (GCC
13.3 ARM hard-float cross compiler). No game files are needed to build.

```sh
sh port/miyooa30/build.sh
sh port/miyooa30/scripts/check-a30.sh
sh port/miyooa30/scripts/package-a30.sh
```

Outputs are written to `port/miyooa30/build/a30/` (`jsr_a30` and `jsrsetup`)
and the release zip to `port/miyooa30/dist/Jet-Set-Radio-A30.zip`. Build
outputs and release archives are git-ignored.

Full toolchain, image-input, host-gate and packaging details are in
[`port/miyooa30/README.md`](port/miyooa30/README.md).

## Status and verification

The host gate and on-device checks passed as of December 2026:

- Host: `jsr_a30` and `jsrsetup` link as ARM ELF32, require at most
  `GLIBC_2.23`, do not link `libstdc++`, and the load-only QEMU test resolves
  **0 unresolved imports**, runs constructors and finds **16/16** Java
  methods.
- Device: Mali-400 OpenGL ES 2.0 context, 640×480 offscreen target, rotated
  presentation, JNI setup, 44.1 kHz audio and native pad input all came up.
- First-run setup: the real launcher displayed the artwork, extracted the full
  1.2 GB / 625-file tree in about three minutes, installed
  `libjetsetradio.so`, removed the installers and booted the game into a
  stage.

Detailed history and current gates are in [`docs/STATUS.md`](docs/STATUS.md).
On-device verification steps are in [`docs/DEVICE-TEST.md`](docs/DEVICE-TEST.md).

## Known limitations

- The A30 has one analog stick. It controls movement only; there is no manual
  camera look. **X** centres the camera.
- All screens run at a 30 Hz host cadence. This is a 30 FPS port, not a 60 FPS
  port.
- The first-run setup extracts about 1.2 GB on-device and can take several
  minutes. Keep the device powered and allow about 2.0 GB of free space.
- The Android `Heritage` bonus video is skipped; engine cutscenes are not.
- The Stage 5 pipe gate is activated by stage block streaming and pops in at
  its block activation distance. The LOD, ball-clip, visible-circle and
  persistent-object overrides do not change it.
- Sleep/resume, shutdown hooks and Android services not described here are
  not implemented.
- This is a hobby port; verify behavior on your own device and keep backups
  of your saves.

## Upstream and credits

- **[aks796/android32](https://github.com/aks796/android32)** — MIT-licensed
  Android runtime and loader work from which the JNI/runtime shims derive.
- **[lemasterxar5/jet-set-radio-nx](https://github.com/lemasterxar5/jet-set-radio-nx)**
  — the related Nintendo Switch wrapper and shared JSR hook work.
- **ctw-a30 / [mafradon/GTACTW-Port-R36s](https://github.com/mafradon/GTACTW-Port-R36s)**
  — source of the A30 display/loading and launcher patterns used here; see
  [NOTICE.md](NOTICE.md) for the provenance and redistribution caveats.
- **Khronos Group** — EGL/GLES headers vendored under
  `port/miyooa30/third_party-include/`.
- **SDL2, zlib, miniz and the GCC/binutils maintainers** — graphics, audio,
  compression and toolchain foundations.
- **SEGA and the original Jet Set Radio creators** — the game, its code and
  its artwork belong to their respective rights holders.

## Licensing and provenance

No game code, APK, OBB, library or commercial asset is included. This
repository preserves existing notices and component licenses; it does not add
a new license to the port's own modifications. In particular, parts derived
from `ctw-a30` have an upstream with no license file and must not be
redistributed without permission. Read [`NOTICE.md`](NOTICE.md) before copying
or publishing anything from this repository.
