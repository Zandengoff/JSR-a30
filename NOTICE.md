# Notice and provenance

This is an unofficial Jet Set Radio port for the Miyoo A30. No Jet Set Radio
APK, OBB, game library or game asset is included; users must supply their own
legally obtained Android copy.

## Third-party and derived code

- `so_util.c/h`, `a30_present.c/h` and the A30 build/launcher patterns are
  derived from the local `ctw-a30` project. Its upstream
  (`mafradon/GTACTW-Port-R36s`) has no license file; treat that code as
  all-rights-reserved and do not redistribute it without permission.
- `jni_core.c`, `jsr_java.c`, the JSR hook logic and the runtime shims are
  derived from the MIT-licensed `android32` runtime and the Jet Set Radio NX
  port. Keep the original copyright and permission notices with those parts.
- Khronos EGL/GLES headers vendored in `port/miyooa30/third_party-include/`
  retain their own Khronos/Apache-2.0 headers and notices.
- The SDL header shim in `port/miyooa30/third_party-include/SDL2/` and any
  other vendored headers retain their original notices.
- `port/miyooa30/Dockerfile` describes the shared `a30-toolchain` image used
  by the port. The root filesystem, sysroot and SDL include inputs are
  third-party build inputs and are not included in this repository.

## License status

This repository does not assign a new project-wide license to the port's own
modifications. Some derived components retain MIT or other notices; others
come from an upstream with no license file. Review the applicable rights and
obtain permission from the relevant authors before redistributing source or
binaries.

Jet Set Radio, SEGA and related names and artwork belong to their respective
rights holders. Acknowledgements do not grant any rights to the game or its
assets.
