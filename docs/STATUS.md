# A30 port status

## Current status

- [x] Toolchain and host cross-build
- [x] GLES2 context, 640×480 virtual framebuffer, rotated presentation
- [x] Depth/stencil attachment verified on Mali-400 with depth16 fallback
- [x] Controller input, camera-centre patch and A30 mapping
- [x] Audio: engine OGG streams and host-mixed SOSB one-shots
- [x] On-device boot, gameplay and save/load validation
- [x] First-run setup UI, OBB extraction, APK library installation and cleanup
- [x] Runtime menu artwork generation from the game's own OBB
- [x] Draw-distance, LOD and shadow stability settings
- [ ] Broader play-through testing across every stage and device variant

## Host gate results (2026-12-01)

- `port/miyooa30/build.sh`: `jsr_a30` and `jsrsetup` link as ARM ELF32.
- `check-a30.sh`: glibc floor at most `GLIBC_2.23`, no `libstdc++`, expected
  SDL2/GLES2/zlib `DT_NEEDED` entries.
- `load-only.sh`: **0 unresolved imports**; constructors run; **16/16** Java
  methods found; `JNI_OnLoad` returns `0x10006`; exit code 0.
- Fixed arena test: `/dev/zero` maps exactly at `0x20000000`.
- Bionic QEMU boundary tests: `stat`, `dirent`, `fopen`, `mkdir`, `setjmp` and
  pthread mutex pass.
- Real OBB extraction on the host: 1.2 GB, `DATA/PVR/FAT.DAT` and `CUSTOM/`
  present; PNG decoding and setup artwork composition verified.

## Device validation (2026-12-01)

- Deployed to `/mnt/SDCARD/Roms/A30PORTS/Jet Set Radio/`.
- The device firmware has no usable `unzip`; the data tree was pre-extracted
  on the host for this run (625 files, 1.2 GB).
- Mali-400 reports OpenGL ES 2.0; 640×480 offscreen target with rotated
  presentation to the 480×640 panel.
- JNI lookup succeeds; SDL audio opens at 44.1 kHz; A advances the intro;
  stick/D-pad input moves the character.
- Gameplay FPS: about 29.9–30.0 FPS (33.3 ms), stable after removing
  `glFinish`. Every screen is paced at 30 Hz (load, title, menus, cutscenes,
  gameplay).
- SOSB one-shot SFX are decoded and mixed by `jsr_osb.c`; `sdShotStop` clears
  looping effects.
- `JSR_LOD_DIST=1000` patches all 46 entries of `mip_model_distance` and
  `ball_clip_far`; `JSR_DRAW_DIST=3000` extends texture-mip distances;
  `JSR_SHADOWS=0` pins `shadowsDisabled` off so the shadow path remains
  enabled and stable.
- FPS is published only to RAM (`/dev/shm/jsr_fps`, with `/tmp/jsr_fps`
  fallback): `fps`, `ms`, `frames`, `min`, `max`, `area`, `hz`, `seq`. No FPS
  lines are written to `/tmp/jsr.log`.
- Vendor "More Games" title-menu item is patched out (MainMenu action 10).
- Menu icon artwork is cropped from `CUSTOM/upsell.png` and written as
  `../Imgs/Jet Set Radio.png` and `.qoi`.
- Controls aligned with the A30 conventions: physical B bottom = jump/confirm,
  physical A right = back, X top = camera centre, Y left = dash, L1/L2 =
  graffiti, R1/R2 = dash. The stick controls movement only; there is no
  manual camera look.
- `Heritage` video is skipped by design.

## First-run setup (2026-12-04)

- Added `jsrsetup`, built with the same toolchain from shared setup sources.
  It draws a 640×480 software surface and presents it rotated through minimal
  SDL2/GLES2.
- Artwork comes from the user's OBB at runtime: `CUSTOM/BACKGROUND1.PNG` is
  scaled into the graffiti background and `CUSTOM/upsell.png` supplies the
  wordmark through the shared `jsr_logo.c` crop/key path.
- The launcher runs `jsrsetup` instead of `unzip`. It streams the OBB ZIP,
  reports per-file progress, installs `libjetsetradio.so` from the APK, and
  removes the installers only after the data tree and library are verified.
- Host validation: full OBB extraction completed to `DATA/PVR/FAT.DAT` and
  `CUSTOM/`; PNG decode, wordmark crop and UI composition tested against the
  real OBB.
- On-device validation (2026-12-04): the extracted tree was moved aside and
  the real launcher started with the APK/OBB in place. The setup screen
  displayed with the graffiti background and wordmark, extracted the full
  1.2 GB / 625-file tree in about three minutes, installed
  `libjetsetradio.so`, removed the installers, and the game booted into the
  stage. The previous tree and saves were kept as `data/files.old` for
  rollback.

## Deliberately skipped

- Android `Heritage` bonus video (7 s H.264/AAC): `playVideo` sets a flag and
  the main loop calls `videoEnd`.
- Switch-only native60/interpolation/collision/pose/event modules.
- OpenAL, mpg123, miniz, FFmpeg and ALSA headers beyond the SDL2 audio path.
- Android services, store, achievements and sharing hooks beyond harmless
  stubs.

## Known limitation

The Stage 5 pipe gate is activated by stage block streaming and pops in at
its block activation distance; the LOD, ball-clip, visible-circle and
persistent-object overrides do not affect it.
