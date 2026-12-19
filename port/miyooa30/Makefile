# Jet Set Radio -- Miyoo A30 host
#
# Built inside the shared a30-toolchain:latest image (see README.md).
# All outputs stay in this port tree.
# Run from port/miyooa30 or use A30_BUILD_DIR via build.sh.
A30_CC      ?= arm-linux-gnueabihf-gcc
A30_SYSROOT ?= /opt/a30sysroot
A30_ROOTFS  ?= /workspace/miyooa30
A30_SDL_INC ?= /workspace/SDL2-2.26.1/include
OUT         ?= build/a30
TARGET      ?= $(OUT)/jsr_a30
SETUP_TARGET ?= $(OUT)/jsrsetup

COMMON := -march=armv7-a -mtune=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard \
          -O2 -g -fno-omit-frame-pointer -ffunction-sections -fdata-sections \
          -D_GNU_SOURCE -D_FILE_OFFSET_BITS=32 -D_TIME_BITS=32 \
          -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -Werror=implicit-function-declaration -Werror=implicit-int \
          -Werror=int-conversion -Werror=incompatible-pointer-types \
          -Werror=return-type \
          --sysroot=$(A30_SYSROOT) \
          -Isrc -Ithird_party-include -I$(A30_SDL_INC)

CFLAGS  ?= $(COMMON)
LDFLAGS := --sysroot=$(A30_SYSROOT) \
           -L$(A30_ROOTFS)/usr/lib -L$(A30_ROOTFS)/usr/miyoo/lib \
           -Wl,--gc-sections \
           -Wl,-rpath-link,$(A30_ROOTFS)/usr/lib \
           -Wl,-rpath-link,$(A30_ROOTFS)/usr/miyoo/lib \
           -Wl,--allow-shlib-undefined -static-libgcc

LIBS    := -lSDL2 -Wl,-l:libGLESv2.so.2 -lz -ldl -lpthread -lm

SRC_C := \
  src/main.c \
  src/log.c \
  src/config.c \
  src/so_util.c \
  src/bionic_a30.c \
  src/gl_thunks.c \
  src/a30_shims.c \
  src/imports_a30.c \
  src/jni_core.c \
  src/jsr_java.c \
  src/jsr_gl.c \
  src/jsr_input.c \
  src/jsr_audio.c \
  src/jsr_osb.c \
  src/jsr_memory.c \
  src/jsr_render_safety.c \
  src/jsr_menu.c \
  src/jsr_icon.c \
  src/jsr_logo.c \
  src/a30_present.c

SRC_S := src/bionic_setjmp.S src/jsr_render_safety_tramp.S
OBJ   := $(patsubst src/%.c,$(OUT)/%.o,$(SRC_C)) $(patsubst src/%.S,$(OUT)/%.o,$(SRC_S))

SETUP_SRC_C := \
  src/jsrsetup.c \
  src/jsr_setup_platform.c \
  src/jsr_setup_ui.c \
  src/jsr_png.c \
  src/jsr_zip.c \
  src/jsr_logo.c
SETUP_OBJ := $(patsubst src/%.c,$(OUT)/setup-%.o,$(SETUP_SRC_C))

.PHONY: all clean
all: $(TARGET) $(SETUP_TARGET)

$(TARGET): $(OBJ)
	@mkdir -p $(dir $@)
	$(A30_CC) $(CFLAGS) -o $@ $(OBJ) $(LDFLAGS) $(LIBS)
	@echo "built $@"

$(SETUP_TARGET): $(SETUP_OBJ)
	@mkdir -p $(dir $@)
	$(A30_CC) $(CFLAGS) -o $@ $(SETUP_OBJ) $(LDFLAGS) $(LIBS)
	@echo "built $@"

$(OUT)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(A30_CC) $(CFLAGS) -MMD -MP -c -o $@ $<

$(OUT)/setup-%.o: src/%.c
	@mkdir -p $(dir $@)
	$(A30_CC) $(CFLAGS) -MMD -MP -c -o $@ $<

$(OUT)/%.o: src/%.S
	@mkdir -p $(dir $@)
	$(A30_CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -rf $(OUT)

-include $(OBJ:.o=.d) $(SETUP_OBJ:.o=.d)
