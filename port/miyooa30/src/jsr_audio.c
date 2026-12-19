/* jsr_audio.c -- the engine's mixer pulled through an SDL2 audio device.
 *
 * BGM/DJ/voice streams come from the engine's audioFillStreamBuffer.  The
 * engine's own SOSB one-shot path stays silent on this port (its per-voice
 * step/rate state is never initialised), so one-shot banks are decoded and
 * mixed here from the original SOSB data captured at bank-load time.
 */
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "a30.h"
#include "jsr_osb.h"
#include "util.h"

#define SOURCE_RATE 44100u
#define STREAM_COUNT 20
#define SOURCE_FRAMES 1024
#define SOURCE_SAMPLES (SOURCE_FRAMES * 2)

static JObj *g_array;
static int16_t *g_buf;
static int32_t g_mix[SOURCE_SAMPLES];
static int g_source_pos;
static int16_t g_previous[2], g_next[2];
static uint32_t g_phase;
static uint32_t g_rate = SOURCE_RATE;
static int g_seeded;

static volatile int g_audio_running;
static volatile int g_audio_paused;

static unsigned long g_blocks, g_invalid, g_active_mask;
static int g_peak, g_reported_sound;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

static SDL_AudioDeviceID g_dev;
static int g_started;

static void *(*g_sound_interface)(void);
static int (*g_game_disabled)(void);
static int (*g_video_running)(void);
static const int *g_language;

/* engine bindings for the SOSB path */
static int (*g_copy_oneshot)(int, const void *, unsigned);
static int (*g_mid_set_bank)(int, int);
static uint8_t *g_one_shot_bank;

static uint8_t *g_bank_image[8];
static unsigned g_bank_size[8];
static OsbVoice g_voices[8];
static int g_voice_bank[8];
static int g_voice_gain[8];
static int g_shot_count;

int jsr_audio_bank_dispatch(void *bank, int type, int id, int arg) {
  if (type == 0x42534f53) { /* "SOSB" */
    const void *data = *(const void *const *)bank;
    unsigned size = *(const unsigned *)((const uint8_t *)bank + 4);
    if (id >= 0 && id < 8 && data && size && size < 4u * 1024u * 1024u) {
      uint8_t *copy = malloc(size);
      if (copy) {
        memcpy(copy, data, size);
        pthread_mutex_lock(&g_lock);
        for (int v = 0; v < 8; v++)
          if (g_voice_bank[v] == id)
            g_voices[v].active = 0;
        free(g_bank_image[id]);
        g_bank_image[id] = copy;
        g_bank_size[id] = size;
        pthread_mutex_unlock(&g_lock);
      }
    }
    if (g_copy_oneshot)
      g_copy_oneshot(id, data, size);
    return 0;
  }
  if (type == 0x42534d53) { /* "SMSB" */
    if (g_mid_set_bank)
      g_mid_set_bank(id, arg);
    return 0;
  }
  return 0;
}

/* sdShotStop(voice): the game stops a slot; clear our mixer voice too. */
int jsr_audio_shot_stop(int voice) {
  if (voice >= 0 && voice < 8) {
    pthread_mutex_lock(&g_lock);
    g_voices[voice].active = 0;
    pthread_mutex_unlock(&g_lock);
  }
  return 0;
}

/* sdShotPlay(voice, bank, sound): start our own mixer voice. */
int jsr_audio_shot_play(int voice, int bank, int sound) {
  if (voice < 0 || voice > 7 || bank < 0 || bank > 7 || sound < 0)
    return 0;
  int count = -1;
  int gain = 1024;
  if (g_one_shot_bank)
    count = *(int *)(g_one_shot_bank + (size_t)bank * 8);
  if (count <= sound)
    return 0;
  if (g_one_shot_bank) {
    const uint8_t *entries =
        *(const uint8_t *const *)(g_one_shot_bank + (size_t)bank * 8 + 4);
    if (entries) {
      float f;
      memcpy(&f, entries + (size_t)sound * 28 + 24, sizeof f);
      if (f > 0.0f && f < 8.0f)
        gain = (int)(f * 1024.0f);
    }
  }
  if (!g_bank_image[bank] || !g_bank_size[bank])
    return 0;
  OsbProgram prog;
  if (jsr_osb_program(g_bank_image[bank], g_bank_size[bank], (unsigned)sound,
                      &prog) != 0)
    return 0;
  pthread_mutex_lock(&g_lock);
  jsr_osb_start(&g_voices[voice], &prog);
  g_voice_bank[voice] = bank;
  g_voice_gain[voice] = gain;
  g_shot_count++;
  pthread_mutex_unlock(&g_lock);
  if (g_shot_count <= 8)
    debugPrintf("[audio] osb play v=%d b=%d s=%d gain=%d len=%u\n", voice,
                bank, sound, gain, prog.length);
  return 0;
}

void jsr_audio_bind(so_module *module) {
  g_sound_interface = (void *)so_try_find_addr_rx(module, "_ZN13AudioPlayback17GetSoundInterfaceEv");
  g_game_disabled = (int (*)(void))so_try_find_addr_rx(module, "_ZN12CApplication14IsGameDisabledEv");
  g_video_running = (int (*)(void))so_try_find_addr_rx(module, "_Z20IsVideoPlayerRunningv");
  g_language = (const int *)so_try_find_addr_rx(module, "androidLang");
  g_copy_oneshot = (int (*)(int, const void *, unsigned))so_try_find_addr_rx(
      module, "_Z15CopyOneShotBankaPKvj");
  g_mid_set_bank = (int (*)(int, int))so_try_find_addr_rx(
      module, "_ZN13AudioPlayback10MidSetBankEii");
  g_one_shot_bank = (uint8_t *)so_try_find_addr_rx(module, "OneShotBank");
  debugPrintf("[audio] engine mixers: GetSoundInterface=%p IsGameDisabled=%p video=%p lang=%p\n",
              (void *)g_sound_interface, (void *)g_game_disabled,
              (void *)g_video_running, (const void *)g_language);

  {
    static const uint8_t prefix[] = {0x10, 0xb5, 0x44, 0xf6, 0x53, 0x74, 0xc4, 0xf2};
    if (module->state == SO_STAGED && module->load_size > 0x254024u &&
        !memcmp((uint8_t *)module->load_base + 0x25401c, prefix, sizeof prefix)) {
      uint32_t stub[] = {0xf000f8dfu, (uint32_t)(uintptr_t)jsr_audio_bank_dispatch};
      memcpy((uint8_t *)module->load_base + 0x25401c, stub, sizeof stub);
      __builtin___clear_cache((char *)module->load_base + 0x25401c,
                              (char *)module->load_base + 0x25401c + sizeof stub);
      debugPrintf("[audio] SOSB bank hook installed\n");
    }
  }
  {
    static const uint8_t prefix[] = {0x08, 0xb5, 0xce, 0xf7, 0x01, 0xfa, 0x00, 0x20};
    if (module->state == SO_STAGED && module->load_size > 0x253b18u &&
        !memcmp((uint8_t *)module->load_base + 0x253b10, prefix, sizeof prefix)) {
      uint32_t stub[] = {0xf000f8dfu, (uint32_t)(uintptr_t)jsr_audio_shot_stop};
      memcpy((uint8_t *)module->load_base + 0x253b10, stub, sizeof stub);
      __builtin___clear_cache((char *)module->load_base + 0x253b10,
                              (char *)module->load_base + 0x253b10 + sizeof stub);
      debugPrintf("[audio] SOSB stop hook installed\n");
    }
  }
  {
    static const uint8_t prefix[] = {0x07, 0x29, 0x10, 0xb5, 0x03, 0xdd, 0x4f, 0xf0};
    if (module->state == SO_STAGED && module->load_size > 0x253a7cu &&
        !memcmp((uint8_t *)module->load_base + 0x253a74, prefix, sizeof prefix)) {
      uint32_t stub[] = {0xf000f8dfu, (uint32_t)(uintptr_t)jsr_audio_shot_play};
      memcpy((uint8_t *)module->load_base + 0x253a74, stub, sizeof stub);
      __builtin___clear_cache((char *)module->load_base + 0x253a74,
                              (char *)module->load_base + 0x253a74 + sizeof stub);
      debugPrintf("[audio] SOSB play hook installed\n");
    }
  }
}

static int16_t clamp_sample(int32_t value) {
  if (value > 32767)
    return 32767;
  if (value < -32768)
    return -32768;
  return (int16_t)value;
}

/* Pull one engine buffer for every stream and mix it. g_lock held. */
static void refill_locked(void) {
  memset(g_mix, 0, sizeof g_mix);
  if (!g_array || !g_buf || !g_nat.audioFillStreamBuffer) {
    g_source_pos = 0;
    return;
  }
  for (int stream = 0; stream < STREAM_COUNT; stream++) {
    memset(g_buf, 0, SOURCE_SAMPLES * sizeof *g_buf);
    int samples = g_nat.audioFillStreamBuffer(g_jni_env, g_lib_cls, stream,
                                              g_array, SOURCE_SAMPLES);
    if (samples < 0 || samples > SOURCE_SAMPLES) {
      if (g_invalid++ < 4)
        debugPrintf("[audio] stream %d returned invalid sample count %d\n",
                    stream, samples);
      continue;
    }
    if (samples)
      g_active_mask |= 1u << stream;
    samples &= ~1;
    for (int sample = 0; sample < samples; sample++)
      g_mix[sample] += g_buf[sample];
  }
  g_source_pos = 0;
}

/* Next resampled source frame in 44100 Hz space. g_lock held. */
static void source_frame_locked(int16_t frame[2]) {
  if (g_source_pos >= SOURCE_FRAMES)
    refill_locked();
  int left = g_mix[g_source_pos * 2];
  int right = g_mix[g_source_pos * 2 + 1];
  for (int v = 0; v < 8; v++) {
    if (!g_voices[v].active)
      continue;
    int s = jsr_osb_next(&g_voices[v]);
    s = (s * g_voice_gain[v]) >> 10;
    left += s;
    right += s;
  }
  frame[0] = clamp_sample(left);
  frame[1] = clamp_sample(right);
  g_source_pos++;
}

/* SDL audio callback: no long blocking, but the engine pull is the work. */
static void audio_callback(void *userdata, Uint8 *stream, int len) {
  (void)userdata;
  int16_t *out = (int16_t *)stream;
  int frames = len / (int)(2 * sizeof *out);
  memset(stream, 0, (size_t)len);

  if (!g_audio_running || g_audio_paused)
    return;

  pthread_mutex_lock(&g_lock);
  if (!g_audio_running || g_audio_paused || !g_array) {
    pthread_mutex_unlock(&g_lock);
    return;
  }
  if (!g_seeded) {
    source_frame_locked(g_previous);
    source_frame_locked(g_next);
    g_seeded = 1;
  }
  for (int frame = 0; frame < frames; frame++) {
    for (int channel = 0; channel < 2; channel++) {
      int32_t value = (int32_t)(((int64_t)g_previous[channel] * (g_rate - g_phase) +
                                 (int64_t)g_next[channel] * g_phase) / g_rate);
      out[frame * 2 + channel] = (int16_t)value;
      int magnitude = value < 0 ? -value : value;
      if (magnitude > g_peak)
        g_peak = magnitude;
    }
    g_phase += SOURCE_RATE;
    while (g_phase >= g_rate) {
      g_phase -= g_rate;
      memcpy(g_previous, g_next, sizeof g_previous);
      source_frame_locked(g_next);
    }
  }
  g_blocks++;
  if ((!g_reported_sound && g_peak) || (g_blocks % 1024) == 0) {
    debugPrintf("[audio] PCM: %lu blocks, streams 0x%05lx, peak %d, invalid %lu\n",
                g_blocks, g_active_mask, g_peak, g_invalid);
    if (!g_reported_sound && !g_peak) {
      const uint8_t *sound = g_sound_interface ? g_sound_interface() : NULL;
      debugPrintf("[audio] silent source: mixer=%p enabled=%d gameDisabled=%d video=%d language=%d\n",
                  (const void *)sound, sound ? sound[0] : -1,
                  g_game_disabled ? g_game_disabled() : -1,
                  g_video_running ? g_video_running() : -1,
                  g_language ? *g_language : -1);
    }
    if (g_peak)
      g_reported_sound = 1;
    g_active_mask = 0;
    g_peak = 0;
  }
  pthread_mutex_unlock(&g_lock);
}

static void release_stream_array(void) {
  if (g_array)
    jni_release(g_array);
  g_array = NULL;
  g_buf = NULL;
}

int jsr_audio_start(void) {
  if (g_started)
    return 1;
  if (!g_nat.audioFillStreamBuffer) {
    debugPrintf("[audio] engine audioFillStreamBuffer is missing\n");
    return 0;
  }

  if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
    debugPrintf("[audio] SDL audio init failed: %s\n", SDL_GetError());
    return 0;
  }

  SDL_AudioSpec want, have;
  SDL_zero(want);
  want.freq = (int)SOURCE_RATE;
  want.format = AUDIO_S16SYS;
  want.channels = 2;
  want.samples = 2048;
  want.callback = audio_callback;
  want.userdata = NULL;

  g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have,
                              SDL_AUDIO_ALLOW_FREQUENCY_CHANGE |
                              SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
  if (!g_dev) {
    debugPrintf("[audio] SDL_OpenAudioDevice failed: %s\n", SDL_GetError());
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return 0;
  }
  if (have.format != AUDIO_S16SYS || have.channels != 2) {
    debugPrintf("[audio] SDL returned format=0x%x channels=%d; need S16 stereo\n",
                (unsigned)have.format, (int)have.channels);
    SDL_CloseAudioDevice(g_dev);
    g_dev = 0;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return 0;
  }
  g_rate = have.freq > 0 ? (uint32_t)have.freq : SOURCE_RATE;

  pthread_mutex_lock(&g_lock);
  g_array = jni_array('S', SOURCE_SAMPLES);
  if (!g_array || !g_array->a.data) {
    pthread_mutex_unlock(&g_lock);
    debugPrintf("[audio] no Java short[] for the engine's streams\n");
    SDL_CloseAudioDevice(g_dev);
    g_dev = 0;
    release_stream_array();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return 0;
  }
  g_buf = g_array->a.data;
  g_source_pos = SOURCE_FRAMES;
  g_seeded = 0;
  g_phase = 0;
  g_blocks = g_invalid = g_active_mask = 0;
  g_peak = g_reported_sound = 0;
  g_audio_paused = 0;
  g_audio_running = 1;
  pthread_mutex_unlock(&g_lock);

  SDL_PauseAudioDevice(g_dev, 0);
  g_started = 1;

  debugPrintf("[audio] %d stereo streams at %u Hz -> SDL device %u Hz, "
              "%d frames/callback, S16 stereo\n",
              STREAM_COUNT, SOURCE_RATE, g_rate, (int)have.samples);
  return 1;
}

void jsr_audio_pause(int paused) {
  if (!g_started || !g_dev)
    return;
  pthread_mutex_lock(&g_lock);
  g_audio_paused = paused ? 1 : 0;
  pthread_mutex_unlock(&g_lock);
  SDL_PauseAudioDevice(g_dev, g_audio_paused ? 1 : 0);
}

void jsr_audio_stop(void) {
  if (!g_started && !g_dev)
    return;

  pthread_mutex_lock(&g_lock);
  g_audio_running = 0;
  pthread_mutex_unlock(&g_lock);

  if (g_dev) {
    SDL_CloseAudioDevice(g_dev);
    g_dev = 0;
  }

  pthread_mutex_lock(&g_lock);
  release_stream_array();
  g_started = 0;
  g_seeded = 0;
  g_audio_paused = 0;
  g_source_pos = SOURCE_FRAMES;
  unsigned long blocks = g_blocks, invalid = g_invalid;
  pthread_mutex_unlock(&g_lock);

  SDL_QuitSubSystem(SDL_INIT_AUDIO);
  debugPrintf("[audio] stopped after %lu blocks (%lu invalid responses)\n",
              blocks, invalid);
}
