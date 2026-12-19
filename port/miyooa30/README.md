# Jet Set Radio on the Miyoo A30 — build and packaging

ARMv7 host and packaging tree for the Miyoo A30 port of Jet Set Radio
(Allwinner A33, Mali-400 MP, 480×640 panel, glibc 2.23 / Linux 3.4,
spruceOS).

The host is a normal 32-bit ARM hard-float Linux program. The game's Android
`armeabi-v7a` `libjetsetradio.so` is supplied by the user and loaded at run
time; no game library or game data is built or shipped from this tree.

## Layout

| Path | Purpose |
| --- | --- |
| `Makefile` | Cross-compiles `jsr_a30` (game host) and `jsrsetup` (first-run setup UI) into `build/a30/`. |
| `build.sh` | Runs the build inside the `a30-toolchain:latest` image. |
| `Dockerfile` | Definition of the shared GCC 13.3 ARM cross-toolchain image (needs third-party rootfs inputs described below). |
| `src/main.c`, `a30.h` | Host entry point, window/GL setup, JNI bootstrap, 30 Hz loop and engine patches. |
| `src/a30_present.c/h`, `jsr_gl.c`, `gl_thunks.c/h` | Rotated 640×480 → 480×640 presentation, offscreen FBO, depth/stencil fallback and soft-float GL bridges. |
| `src/so_util.c/h`, `imports_a30.c`, `bionic_a30.c/h`, `bionic_setjmp.S`, `a30_shims.c` | ELF loader, import table, bionic ABI shims, setjmp layout and glibc symbol-version shims. |
| `src/jni_core.c`, `jni.h`, `jsr_java.c` | In-process JNI environment and the Java method hooks the engine calls. |
| `src/jsr_memory.c` | Guards the engine's fixed `0x20000000` arena during loading. |
| `src/jsr_input.c` | SDL2 controller/joystick/keyboard input and A30 button mapping. |
| `src/jsr_audio.c`, `jsr_osb.c/h` | SDL2 audio output, OGG stream pump and host SOSB one-shot mixer. |
| `src/jsr_render_safety.c/h`, `jsr_menu.c` | Empty-shadow-batch guard and removal of the vendor "More Games" menu item. |
| `src/config.c`, `log.c`, `rt_*.h`, `switch.h`, `util.h`, `dcr_path.h` | Optional `config.ini` reader and RAM-backed logging/helpers. |
| `src/jsrsetup.c`, `jsr_setup_platform.c/h`, `jsr_setup_ui.c/h`, `jsr_zip.c/h`, `jsr_png.c/h`, `jsr_logo.c/h`, `jsr_icon.c`, `jsr_osb.c/h` | On-device setup screen, streaming ZIP/PNG decoding, wordmark/menu icon generation and shared helper code. |
| `launcher/Jet Set Radio.sh` | spruceOS A30PORTS launcher; staged as `Jet Set Radio.sh`. |
| `scripts/` | Host verification, packaging and loader/import checks. |
| `third_party-include/` | Vendored Khronos EGL/GLES headers and the SDL header shim. |

## 1. Get the toolchain image

The build runs inside `a30-toolchain:latest`, a GCC 13.3 cross compiler for
`arm-linux-gnueabihf` built against a Debian buster glibc 2.28 sysroot so the
resulting binaries require no symbols newer than the A30's glibc 2.23.

If the image is already present, skip to step 2.

The image definition is in `Dockerfile`. Building it needs an `ubuntu24/`
build-context tree that is **not** part of this repository:

```text
port/miyooa30/
  ubuntu24/
    a30rootfs/miyooa30       # A30 target root filesystem (libs, SDL2 mali backend)
    sdl2-include/include     # SDL2 2.26.1 headers
    a30sysroot               # Debian buster armhf sysroot (glibc 2.28)
```

These are third-party binaries/system files and are not distributed here.
With the inputs in place:

```sh
cd port/miyooa30
docker build --network=host -f Dockerfile -t a30-toolchain:latest .
```

The build script checks that the image exists before running Docker.

## 2. Build

From the repository root:

```sh
sh port/miyooa30/build.sh
```

This mounts the repository at `/src` and builds in `a30-toolchain:latest`. By
default outputs land in `port/miyooa30/build/a30/`:

```text
port/miyooa30/build/a30/jsr_a30     # game host
port/miyooa30/build/a30/jsrsetup    # first-run setup UI
```

Useful overrides:

- `A30_IMAGE` — Docker image name (default `a30-toolchain:latest`).
- `A30_BUILD_DIR` — host output directory (default
  `port/miyooa30/build/a30`; passed to the container as `/builddir`).
- `A30_CC`, `A30_SYSROOT`, `A30_ROOTFS`, `A30_SDL_INC` — Makefile variables
  when building directly. The default values use paths inside the toolchain
  image (`/opt/a30sysroot`, `/workspace/miyooa30`,
  `/workspace/SDL2-2.26.1/include`).

## 3. Host-side checks

After building:

```sh
sh port/miyooa30/scripts/check-a30.sh
```

Checks both binaries for ARM ELF32, glibc floor ≤ 2.23, no `libstdc++` and no
absolute source/build path in `DT_NEEDED`, and prints their `DT_NEEDED` lists.
Pass explicit binary paths as arguments to check other builds.

Load-only smoke test with your own library (requires Docker and
`a30-toolchain:latest`):

```sh
sh port/miyooa30/scripts/load-only.sh /path/to/folder-containing/libjetsetradio.so
```

It runs under `qemu-arm-static` with `JSR_LOAD_ONLY=1` and prints the log. A
good run ends with no unresolved imports and `LOAD_ONLY OK`.

Compare a library's undefined symbol set with `src/imports_a30.c`:

```sh
sh port/miyooa30/scripts/check-imports.sh /path/to/libjetsetradio.so
```

## 4. Package a release

```sh
sh port/miyooa30/scripts/package-a30.sh
```

This stages the release in `port/miyooa30/dist/` and creates
`port/miyooa30/dist/Jet-Set-Radio-A30.zip` when `zip` is installed. The
package contains only:

```text
Jet Set Radio.sh
Jet Set Radio/
  jsr_a30
  jsrsetup
  README.md
  NOTICE.md
```

APK, OBB, data/log files and any extracted game files are never added to the
release zip. The user supplies `libjetsetradio.so` and `data/files/` at run
time (or lets `jsrsetup` extract them from their APK/OBB on first launch).

Install layout on the SD card:

```text
/mnt/SDCARD/Roms/A30PORTS/
  Jet Set Radio.sh
  Jet Set Radio/
    jsr_a30
    jsrsetup
    yourown.apk                      # user supplied
    main.7.com.sega.jetsetradio.obb  # user supplied
```

After the first run, the game folder also contains `libjetsetradio.so` and
`data/files/`; the launcher removes the APK/OBB only after setup verifies
both. See the root [`README.md`](../../README.md) for user installation,
controls and runtime settings.

## Runtime configuration

The launcher exports defaults; edit the `export` lines in
`launcher/Jet Set Radio.sh` (the installed `Jet Set Radio.sh`) to override
them:

| Variable | Default | Notes |
| --- | --- | --- |
| `A30_ROTATE` | `90` | `0`, `90`, `180`, `270` |
| `A30_FLIP_X`, `A30_FLIP_Y` | `0` | Set to `1` to flip an axis |
| `A30_PANEL_W`, `A30_PANEL_H` | detected | Override physical panel size |
| `A30_FILTER` | `nearest` | `nearest` or `linear` |
| `A30_DEPTH24` | `1` | `0` forces the depth16 fallback |
| `A30_PRESENT_DEBUG` | unset | Log FBO status/pixel diagnostics |
| `A30_PAD_PROBE` | unset | Log controller button/axis changes |
| `A30_KEYBOARD` | unset | Use keyboard-only input fallback |
| `JSR_LOD_DIST` | `1000` | LOD/far-clip table patch distance |
| `JSR_DRAW_DIST` | `3000` | Texture-mip draw distance patch |
| `JSR_SHADOWS` | `0` | `0` keeps `shadowsDisabled` off/stable |
| `JSR_FPS` | enabled | Set `0` to disable `/dev/shm/jsr_fps` writes |
| `JSR_LIBRARY` | `libjetsetradio.so` | Alternate library name to load |

The log is RAM-backed at `/tmp/jsr.log`; FPS state is written only to
`/dev/shm/jsr_fps` (fallback `/tmp/jsr_fps`). Nothing is written to the SD
card for diagnostics.

## Source notes

- The engine library is Android soft-float ARM; the host and system libraries
  are hard-float. Float-bearing GL/libm imports go through `gl_thunks.c`;
  integer/pointer imports bind directly.
- `a30_present.c` verifies the depth/stencil attachment and falls back to
  separate renderbuffers when the Mali driver rejects a packed one.
- `jsrsetup` uses its own streaming ZIP/PNG readers so no external `unzip` is
  needed on the A30.
- Full architecture, engine patches, variable reference and verification
  results are in [`docs/A30.md`](../../docs/A30.md),
  [`docs/DEVICE-TEST.md`](../../docs/DEVICE-TEST.md) and
  [`docs/STATUS.md`](../../docs/STATUS.md).

## Licensing

See the root [`NOTICE.md`](../../NOTICE.md). No game files are included and
no new project-wide license is assigned; review provenance before
redistribution.
