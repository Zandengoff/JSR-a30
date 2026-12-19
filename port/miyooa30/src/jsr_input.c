/* jsr_input.c -- native controller input for the Miyoo A30.
 *
 * Jet Set Radio accepts native pad state through updateInput(); there are no
 * touch calls here (sendTouch is never used on this port). The engine also
 * polls one tiny function for "camera centre", patched to report the X button.
 * jsr_input_install().
 *
 * updateInput's thirteen ints are
 *   left, right, up, down, jump, back, graffiti, dash, pause,
 *   left_x, left_y, right_x, right_y
 * with the axes in -127..127.
 *
 * The A30 has one analogue stick. It drives left_x/left_y (movement) only.
 * The physical X button taps the engine's camera-centre hook; there is no
 * right-stick camera. The D-pad keeps the engine's digital direction bits for
 * menus/movement. Every button also has a keyboard-scancode equivalent
 * because several A30 firmware builds expose the built-in pad as key events.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "a30.h"
#include "util.h"

/* Physical layout on the A30, following the A30 JGR port conventions:
 *   physical B (bottom)     -> jump / confirm
 *   physical A (right)      -> back / cancel
 *   physical X (top)        -> camera centre
 *   physical Y (left)       -> dash (also R1/R2)
 *   L1 shoulder / L2 rear   -> graffiti
 *   physical Y (left)       -> dash (also R1/R2)
 *   Start                   -> pause
 *   Select                  -> backPressed() (engine's "back" callback)
 *   Home / Escape           -> g_exit_requested
 * The right-stick axes stay zero; X only taps camera centre.
 */
#define STICK_DEADZONE 0.12f

/* Referenced by the engine-side patches; kept global on purpose. */
uintptr_t jsr_input_camera_tail;
uintptr_t jsr_input_camera_flag;

static SDL_GameController *g_gc;
static SDL_Joystick *g_joy;
static int g_connected;
static int g_inited;

static int g_camera_button;        /* sampled X button, read by the engine stub */
static int g_keyboard_force;
static int g_pad_probe;
static unsigned g_probe_count;
static int g_select_prev;
static int g_native_state[13];
static int g_native_last_connected = -1;
static unsigned g_poll_count;

/* ------------------------------------------------------------ the L1 stub */

/* Runs in the engine's own thread, from the patched ARM code. int-only: the
 * engine is soft-float. Returns the X button sampled by the last poll. */
static int camera_button(void) {
  return g_camera_button ? 1 : 0;
}

int jsr_input_install(so_module *module) {
  static const uint8_t prefix[] = {0x08, 0xb5, 0x0a, 0x4b, 0x7b, 0x44, 0x1b, 0x68};
  if (!module || module->state != SO_STAGED ||
      module->load_size < 0x63de6cu ||
      memcmp((uint8_t *)module->load_base + 0x270004, prefix, sizeof prefix) != 0)
    return 0;

  uintptr_t base = (uintptr_t)module->load_virtbase;
  jsr_input_camera_tail = base + 0x27000d;
  jsr_input_camera_flag = base + 0x63de68;

  /* Thumb-2 "ldr.w pc, [pc, #0]" + the address of camera_button. */
  uint32_t stub[] = {0xf000f8dfu, (uint32_t)(uintptr_t)camera_button};
  memcpy((uint8_t *)module->load_base + 0x270004, stub, sizeof stub);
  __builtin___clear_cache((char *)module->load_base + 0x270004,
                          (char *)module->load_base + 0x270004 + sizeof stub);

  debugPrintf("[input] camera-centre patch installed at 0x270004 (X)\n");
  return 1;
}

/* ------------------------------------------------------------- SDL device */

static void close_pad(void) {
  if (g_gc) {
    SDL_GameControllerClose(g_gc);
    g_gc = NULL;
    g_joy = NULL;
  } else if (g_joy) {
    SDL_JoystickClose(g_joy);
    g_joy = NULL;
  }
  g_connected = 0;
}

static void open_pad(void) {
  if (g_connected)
    return;
  int count = SDL_NumJoysticks();
  if (count <= 0)
    return;

  for (int i = 0; i < count; i++) {
    if (!SDL_IsGameController(i))
      continue;
    g_gc = SDL_GameControllerOpen(i);
    if (!g_gc)
      continue;
    g_joy = SDL_GameControllerGetJoystick(g_gc);
    g_connected = 1;
    debugPrintf("[input] game controller '%s' (SDL index %d, %d axes)\n",
                SDL_GameControllerName(g_gc), i,
                g_joy ? SDL_JoystickNumAxes(g_joy) : -1);
    return;
  }

  for (int i = 0; i < count; i++) {
    g_joy = SDL_JoystickOpen(i);
    if (!g_joy)
      continue;
    g_connected = 1;
    debugPrintf("[input] joystick '%s' (SDL index %d, %d buttons, %d axes, %d hats)\n",
                SDL_JoystickName(g_joy), i,
                SDL_JoystickNumButtons(g_joy), SDL_JoystickNumAxes(g_joy),
                SDL_JoystickNumHats(g_joy));
    return;
  }
}

void jsr_input_init(void) {
  close_pad();
  if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0)
    debugPrintf("[input] SDL controller init: %s (keyboard fallback only)\n",
                SDL_GetError());

  g_keyboard_force = getenv("A30_KEYBOARD") != NULL;
  g_pad_probe = getenv("A30_PAD_PROBE") != NULL;
  if (!g_keyboard_force)
    open_pad();
  if (!SDL_GetKeyboardState(NULL))
    debugPrintf("[input] no SDL keyboard state either\n");

  g_poll_count = 0;
  g_camera_button = 0;
  g_select_prev = 0;
  g_native_last_connected = -1;
  memset(g_native_state, 0, sizeof g_native_state);
  g_inited = 1;

  debugPrintf("[input] A30 mapping: stick=move, D-pad=digital, "
              "B=jump A=back L1/L2=graffiti R1/R2/Y=dash Start=pause Select=back; "
              "X=camera-centre L2/R2=camera-rotate; keys LCtrl/Space/X/Return\n");
}

void jsr_input_shutdown(void) {
  close_pad();
  g_native_last_connected = -1;
  g_select_prev = 0;
  g_camera_button = 0;
  g_inited = 0;
}

int jsr_input_pad_connected(void) {
  if (!g_inited)
    return 0;
  /* Native pad mode is meaningful for the keyboard fallback too, otherwise
   * the game would fall back to a touch UI the A30 does not have. */
  return (g_connected || SDL_GetKeyboardState(NULL) != NULL) ? 1 : 0;
}

/* ------------------------------------------------------------ one sample */

typedef struct {
  int left, right, up, down;
  int jump, back, camera, graffiti, dash, pause, select, exit_now;
  int cam_left, cam_right;
  float lx, ly, rx, ry; /* -1..1, SDL convention */
} PadBits;

static float axis_unit(Sint16 value) {
  float v = (float)value / 32767.0f;
  if (v > 1.0f) v = 1.0f;
  if (v < -1.0f) v = -1.0f;
  return v;
}

static int stick_native(float v) {
  if (v > -STICK_DEADZONE && v < STICK_DEADZONE)
    return 0;
  /* Rescale so the deadzone edge is the new 0 and full tilt is 127. */
  if (v > 0.0f)
    v = (v - STICK_DEADZONE) / (1.0f - STICK_DEADZONE);
  else
    v = (v + STICK_DEADZONE) / (1.0f - STICK_DEADZONE);
  if (v > 1.0f) v = 1.0f;
  if (v < -1.0f) v = -1.0f;
  return (int)(v * 127.0f + (v >= 0.0f ? 0.5f : -0.5f));
}

static int gc_button(SDL_GameControllerButton b) {
  return g_gc && SDL_GameControllerGetButton(g_gc, b) ? 1 : 0;
}

static int gc_axis_pressed(SDL_GameControllerAxis a) {
  if (!g_gc)
    return 0;
  int v = (int)SDL_GameControllerGetAxis(g_gc, a);
  return (v > 16384 || v < -16384) ? 1 : 0;
}

static void read_gamecontroller(PadBits *p) {
  /* SDL names the A30 face buttons with Xbox positions: SDL A is the bottom
   * button (physical B), SDL B is the right button (physical A).  The A30
   * JGR port uses physical B as confirm/jump and physical A as cancel/back. */
  p->jump = gc_button(SDL_CONTROLLER_BUTTON_A);   /* physical B, bottom */
  p->back = gc_button(SDL_CONTROLLER_BUTTON_B);   /* physical A, right */
  p->camera = gc_button(SDL_CONTROLLER_BUTTON_Y); /* physical X, top */
  p->graffiti = gc_button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER) ||
                gc_axis_pressed(SDL_CONTROLLER_AXIS_TRIGGERLEFT);
  p->dash = gc_button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) ||
            gc_button(SDL_CONTROLLER_BUTTON_X) || /* physical Y, left */
            gc_axis_pressed(SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
  p->pause = gc_button(SDL_CONTROLLER_BUTTON_START);
  p->select = gc_button(SDL_CONTROLLER_BUTTON_BACK);
  p->exit_now = gc_button(SDL_CONTROLLER_BUTTON_GUIDE);

  p->left = gc_button(SDL_CONTROLLER_BUTTON_DPAD_LEFT);
  p->right = gc_button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
  p->up = gc_button(SDL_CONTROLLER_BUTTON_DPAD_UP);
  p->down = gc_button(SDL_CONTROLLER_BUTTON_DPAD_DOWN);

  p->lx = axis_unit(SDL_GameControllerGetAxis(g_gc, SDL_CONTROLLER_AXIS_LEFTX));
  p->ly = axis_unit(SDL_GameControllerGetAxis(g_gc, SDL_CONTROLLER_AXIS_LEFTY));
  p->rx = axis_unit(SDL_GameControllerGetAxis(g_gc, SDL_CONTROLLER_AXIS_RIGHTX));
  p->ry = axis_unit(SDL_GameControllerGetAxis(g_gc, SDL_CONTROLLER_AXIS_RIGHTY));
}

static void read_joystick(PadBits *p) {
  /* Raw A30 pad layout (JGR/SpruceOS): 0=B(bottom), 1=A(right), 2=X(top),
   * 3=Y(left), 4=L1, 5=R1, 6=Select, 7=Start; hat 0 is the D-pad; axes 0/1
   * are the single stick, 4/5 the rear triggers. */
  int nbuttons = SDL_JoystickNumButtons(g_joy);
  int naxes = SDL_JoystickNumAxes(g_joy);
#define JB(n) (n < nbuttons && SDL_JoystickGetButton(g_joy, (n)) ? 1 : 0)
  p->jump = JB(0);   /* physical B, bottom */
  p->back = JB(1);   /* physical A, right */
  p->camera = JB(3); /* physical X, top */
  p->graffiti = JB(4);
  p->dash = JB(5) || JB(2); /* R1 or physical Y, left */
  if (naxes > 4) {
    int v = (int)SDL_JoystickGetAxis(g_joy, 4);
    p->graffiti = p->graffiti || v > 16384 || v < -16384;
  }
  if (naxes > 5) {
    int v = (int)SDL_JoystickGetAxis(g_joy, 5);
    p->dash = p->dash || v > 16384 || v < -16384;
  }
  p->pause = JB(7);
  p->select = JB(6);

#undef JB

  if (SDL_JoystickNumHats(g_joy) > 0) {
    Uint8 hat = SDL_JoystickGetHat(g_joy, 0);
    p->left = (hat & SDL_HAT_LEFT) ? 1 : 0;
    p->right = (hat & SDL_HAT_RIGHT) ? 1 : 0;
    p->up = (hat & SDL_HAT_UP) ? 1 : 0;
    p->down = (hat & SDL_HAT_DOWN) ? 1 : 0;
  }

  if (naxes > 0)
    p->lx = axis_unit(SDL_JoystickGetAxis(g_joy, 0));
  if (naxes > 1)
    p->ly = axis_unit(SDL_JoystickGetAxis(g_joy, 1));
  if (naxes > 2)
    p->rx = axis_unit(SDL_JoystickGetAxis(g_joy, 2));
  if (naxes > 3)
    p->ry = axis_unit(SDL_JoystickGetAxis(g_joy, 3));
}

static void read_keyboard(PadBits *p, const Uint8 *k) {
  if (!k)
    return;
#define KEY(sc) (k[(sc)] != 0)
  p->left |= KEY(SDL_SCANCODE_LEFT);
  p->right |= KEY(SDL_SCANCODE_RIGHT);
  p->up |= KEY(SDL_SCANCODE_UP);
  p->down |= KEY(SDL_SCANCODE_DOWN);
  p->jump |= KEY(SDL_SCANCODE_LCTRL);      /* physical B, bottom */
  p->back |= KEY(SDL_SCANCODE_SPACE);      /* physical A, right */
  p->camera |= KEY(SDL_SCANCODE_X);        /* physical X, top */
  p->dash |= KEY(SDL_SCANCODE_C) || KEY(SDL_SCANCODE_LALT); /* physical Y */
  p->graffiti |= KEY(SDL_SCANCODE_TAB);    /* L2 */
  p->dash |= KEY(SDL_SCANCODE_BACKSPACE);  /* R2 */

  p->graffiti |= KEY(SDL_SCANCODE_T);      /* L1 */
  p->pause |= KEY(SDL_SCANCODE_RETURN) || KEY(SDL_SCANCODE_KP_ENTER);
  p->select |= KEY(SDL_SCANCODE_RCTRL);
  p->exit_now |= KEY(SDL_SCANCODE_ESCAPE) || KEY(SDL_SCANCODE_HOME);
#undef KEY
}

/* --------------------------------------------------------------- polling */

void jsr_input_poll(void) {
  if (!g_inited || !g_nat.updateInput)
    return;

  SDL_PumpEvents();
  const Uint8 *keys = SDL_GetKeyboardState(NULL);

  /* Hot-unplug and lazy hot-plug. */
  if (g_connected && g_joy && !SDL_JoystickGetAttached(g_joy)) {
    debugPrintf("[input] controller disconnected\n");
    close_pad();
  }
  if (!g_connected && !g_keyboard_force && (++g_poll_count % 120u) == 0u)
    open_pad();

  PadBits p;
  memset(&p, 0, sizeof p);
  if (g_gc)
    read_gamecontroller(&p);
  else if (g_joy)
    read_joystick(&p);
  read_keyboard(&p, keys);

  int state[13];
  memset(state, 0, sizeof state);
  state[0] = p.left;
  state[1] = p.right;
  state[2] = p.up;
  state[3] = p.down;
  state[4] = p.jump;
  state[5] = p.back;
  state[6] = p.graffiti;
  state[7] = p.dash;
  state[8] = p.pause;
  /* Movement only: right_x/right_y stay zero. X taps camera centre through
   * the patched engine hook. */
  state[9] = stick_native(p.lx);
  state[10] = stick_native(p.ly); /* engine: up is negative, same as D-pad up */
  state[11] = 0;
  state[12] = 0;
  g_camera_button = p.camera;

  int connected = g_connected || keys != NULL;
  int changed = memcmp(state, g_native_state, sizeof state) != 0 ||
                connected != g_native_last_connected;
  if (changed) {
    g_nat.updateInput(g_jni_env, g_lib_cls, 1,
                      state[0], state[1], state[2], state[3],
                      state[4], state[5], state[6], state[7], state[8],
                      state[9], state[10], state[11], state[12]);
    memcpy(g_native_state, state, sizeof state);
    if (connected != g_native_last_connected) {
      debugPrintf("[input] native input %s; left stick = movement, X = camera centre\n",
                  g_connected ? "connected" : "keyboard fallback");
      g_native_last_connected = connected;
    }
  }

  /* Select is an edge: the engine's own Back handler. */
  if (p.select && !g_select_prev && g_nat.backPressed)
    g_nat.backPressed(g_jni_env, g_lib_cls);
  g_select_prev = p.select;

  if (p.exit_now && !g_exit_requested)
    g_exit_requested = 1;

  if (g_pad_probe) {
    static int last_btn[16] = {-1};
    static int last_axis[8] = {-9999};
    if (g_gc) {
      for (int b = 0; b < 16; b++) {
        int now = SDL_GameControllerGetButton(g_gc, (SDL_GameControllerButton)b);
        if (now != last_btn[b]) {
          last_btn[b] = now;
          debugPrintf("[padprobe] gc button %d -> %d\n", b, now);
        }
      }
    }
    if (g_joy) {
      int na = SDL_JoystickNumAxes(g_joy);
      for (int a = 0; a < na && a < 8; a++) {
        int now = SDL_JoystickGetAxis(g_joy, a);
        if (now < -2000 || now > 2000) {
          if (last_axis[a] < -2000 || last_axis[a] > 2000 ||
              (now > 0) != (last_axis[a] > 0)) {
            last_axis[a] = now;
            debugPrintf("[padprobe] joy axis %d -> %d\n", a, now);
          }
        } else {
          last_axis[a] = 0;
        }
      }
      int nh = SDL_JoystickNumHats(g_joy);
      for (int h = 0; h < nh; h++)
        (void)SDL_JoystickGetHat(g_joy, h);
    }
  }
  if (g_pad_probe && (++g_probe_count % 120u) == 0u) {
    debugPrintf("[padprobe] gc=%p joy=%p conn=%d buttons=%d,%d,%d,%d,%d,%d,%d,%d axes=%d,%d\n",
                (void *)g_gc, (void *)g_joy, g_connected,
                state[0], state[1], state[2], state[3], state[4], state[5],
                state[6], state[7], state[9], state[10]);
  }
}
