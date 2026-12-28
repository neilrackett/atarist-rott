/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/*
 * atari_xpad.c - gamepads through Xpad (https://github.com/neilrackett/
 * atarist-xpad, in lib/xpad): pad 0 of whatever provider a driver in the
 * AUTO folder installed. Without one, nothing here does anything.
 *
 * In play the pad works ROTT's buttons directly, so it needs no key
 * bindings, with its left stick turning and moving in proportion as ROTT's
 * own joystick code does (the d-pad as the arrow keys would). Face buttons
 * by position, named as on an Xbox pad (Xpad's XPAD_X and XPAD_Y follow
 * Linux, where BTN_X is north), as MD/DOOM has them:
 *
 *   d-pad, left stick   turn and move         A (south)  fire
 *   right stick         look up/down, strafe  B (east)   use (open, press)
 *   LT, RT              strafe left, right    X (west)   strafe
 *   LB, RB              previous, next weapon Y (north)  run
 *   left stick click    turn around           Start      menu
 *   Select              map                   Guide      pause
 *
 * Elsewhere (menus, the screens that wait for a key) it presses keys: the
 * d-pad the arrows, A Return, B and Start Escape.
 *
 * With a provider that drives the pad's motors (XPAD_CAP_RUMBLE: COMpad,
 * through the modem port), game events rumble them (ATARI_XpadRumble).
 */

#include "atari_xpad.h"

#if defined(__MINT__)

#include "rt_def.h"

#include <string.h>

#include "atari_vbl.h"
#include "isr.h"
#include "keyb.h"
#include "rt_actor.h"
#include "rt_net.h"
#include "rt_playr.h"
#include "xpad.h"

/* Stick travel (of 127) ignored as noise, and the travel that counts as
 * pushed for the right stick's digital actions. */
#define XPAD_DEADZONE 24
#define XPAD_PUSHED 64

extern int JX, JY;

static const XPAD *pads;
static int looked;
static XPAD_PAD pad;          /* this frame's, or all zero */
static uint32_t keys_down;    /* buttons now held down as keys */
static uint32_t play_buttons; /* buttons seen at the last poll in play */
static uint32_t play_pressed; /* those that went down since the one before */

static void sample(void) {
  XPAD_PAD p;
  if (!looked) {
    looked = 1;
    pads = xpad_find();
  }
  if (pads && xpad_read(pads, 0, &p) && p.type != XPAD_TYPE_NONE)
    pad = p;
  else
    memset(&pad, 0, sizeof(pad));
}

static int in_play(void) {
  return controlupdatestarted && playstate == ex_stillplaying && !ATARI_MenuActive();
}

/* ------------------------------------------------------------------ */
/* Keys, outside play                                                   */
/* ------------------------------------------------------------------ */

static const struct {
  uint32_t button;
  unsigned char scancode;
} key_map[] = {
    {XPAD_UP, sc_UpArrow},    {XPAD_DOWN, sc_DownArrow}, {XPAD_LEFT, sc_LeftArrow},
    {XPAD_RIGHT, sc_RightArrow}, {XPAD_SOUTH, sc_Return}, {XPAD_EAST, sc_Escape},
    {XPAD_START, sc_Escape},
};

/* ------------------------------------------------------------------ */
/* Rumble                                                               */
/* ------------------------------------------------------------------ */

/* Pad 0's motors. Xpad holds a value until it is replaced, so the timing
 * is ours: the VBL counts each motor down, so one can't be left running
 * by a loop that stops pumping (a level loading), and writes the request
 * area only when a motor changes, as a provider may send each change to
 * the pad over a slow link (COMpad: an 8-byte frame at 200 bytes a
 * second). atari_vbl.c stops them however the program ends. */
static XPAD_REQ *req;
static volatile unsigned char rumble_want[2];  /* low, high motor        */
static volatile unsigned short rumble_left[2]; /* VBLs each still runs   */
static volatile unsigned char rumble_ok;       /* in play, not paused    */

/* Buttons that have gone down since play last looked, held still or not: a
 * tap can be over between two of its polls, so the VBL looks too. Two sets,
 * the VBL's and the one being read. */
static volatile uint32_t taps[2];
static volatile unsigned char taps_side;
static uint32_t taps_last; /* the VBL's: held when it last looked */
static int watching; /* the VBL is */
static int menu_done; /* Start, seen held, has pressed its key */

static void watch(void) {
  XPAD_PAD p;
  uint32_t now;

  if (!xpad_read(pads, 0, &p)) return; /* the provider is at it: next time */
  now = p.type != XPAD_TYPE_NONE ? p.buttons : 0;
  taps[taps_side] |= now & ~taps_last;
  taps_last = now;
}

/* Supervisor. */
static void rumble_write(unsigned char low, unsigned char high) {
  req->rumble[0][0] = low;
  req->rumble[0][1] = high;
  req->seq++; /* last, so the provider sees the pair */
}

/* The VBL. */
static void pad_vbl(void) {
  unsigned char now[2];
  int m;

  watch();
  if (!req) return;
  for (m = 0; m < 2; m++) {
    now[m] = 0;
    if (rumble_left[m]) {
      rumble_left[m]--;
      if (rumble_ok) now[m] = rumble_want[m];
    }
  }
  if (now[0] != req->rumble[0][0] || now[1] != req->rumble[0][1]) rumble_write(now[0], now[1]);
}

/* However the program ends (and ATARI_VBL_Remove). */
static void pad_release(void) {
  if (req && (req->rumble[0][0] || req->rumble[0][1])) rumble_write(0, 0);
}

void ATARI_XpadRumble(int low, int high, int vbls) {
  const int level[2] = {low > 255 ? 255 : low, high > 255 ? 255 : high};
  int m;

  if (!pads || !rumble_ok || vbls <= 0) return;
  if (!(pads->caps & XPAD_CAP_RUMBLE)) return;
  if (!req && !(req = xpad_req(pads))) return;
  if (ATARI_VBL_Add(pad_vbl, pad_release)) return; /* 0 once it is */
  /* A stronger one takes over, the longer one sets how long. */
  for (m = 0; m < 2; m++) {
    if (level[m] <= 0) continue;
    if (!rumble_left[m] || level[m] > rumble_want[m]) rumble_want[m] = (unsigned char)level[m];
    if (vbls > rumble_left[m]) rumble_left[m] = (unsigned short)vbls;
  }
}

void ATARI_XpadPump(void) {
  uint32_t want = 0;
  unsigned i;
  int play;

  sample();
  if (!pads) return;
  play = in_play();
  rumble_ok = play && !GamePaused;
  {
    /* Dying, however it comes (shot, burnt, a fall): both motors for most
     * of a second. */
    static int was_alive;
    const int alive = rumble_ok && locplayerstate->health > 0;
    if (was_alive && !alive && rumble_ok) ATARI_XpadRumble(255, 255, 45);
    was_alive = alive;
  }
  if (!play) {
    for (i = 0; i < sizeof(key_map) / sizeof(key_map[0]); i++)
      want |= pad.buttons & key_map[i].button;
  } else {
    want = pad.buttons & XPAD_START; /* the menu, from play */
    if (want) menu_done = 1;
  }
  /* What went down as a key comes up as one, whatever happened between. */
  for (i = 0; i < sizeof(key_map) / sizeof(key_map[0]); i++) {
    const uint32_t b = key_map[i].button;
    if ((want ^ keys_down) & b) ATARI_InjectKey(key_map[i].scancode, (want & b) != 0);
  }
  keys_down = want;
}

/* ------------------------------------------------------------------ */
/* Play                                                                 */
/* ------------------------------------------------------------------ */

/* The next weapon held, from the current one, in the order of the 1-4
 * keys: pistol, two pistols, MP40, the missile weapon. */
static void change_weapon(int step) {
  static const int select[4] = {bt_pistol, bt_dualpistol, bt_mp40, bt_missileweapon};
  const playertype *p = locplayerstate;
  int have[4], slot, k;

  have[0] = 1;
  have[1] = p->HASBULLETWEAPON[wp_twopistol];
  have[2] = p->HASBULLETWEAPON[wp_mp40];
  have[3] = p->missileweapon != -1;
  if (p->weapon == wp_pistol)
    slot = 0;
  else if (p->weapon == wp_twopistol)
    slot = 1;
  else if (p->weapon == wp_mp40)
    slot = 2;
  else
    slot = 3;
  for (k = 1; k < 4; k++) {
    const int s = (slot + step * k + 8) & 3;
    if (have[s]) {
      buttonpoll[select[s]] = true;
      ATARI_TapButton(select[s]); /* one poll may be too short */
      return;
    }
  }
}

/* An analogue axis, when the pad has one and it is pushed. */
static int axis(int8_t v) {
  if (!(pad.flags & XPAD_PAD_ANALOG)) return 0;
  return (v > XPAD_DEADZONE || v < -XPAD_DEADZONE) ? v : 0;
}

void ATARI_XpadTaps(int use) {
  static const struct {
    uint32_t button;
    int does;
  } map[] = {
      {XPAD_SOUTH, bt_attack},   {XPAD_EAST, bt_use},        {XPAD_WEST, bt_strafe},
      {XPAD_NORTH, bt_run},      {XPAD_LT, bt_strafeleft},   {XPAD_RT, bt_straferight},
      {XPAD_SELECT, bt_map},     {XPAD_L3, bt_turnaround},
  };
  const int side = taps_side;
  uint32_t t;
  unsigned i;

  play_pressed = 0;
  sample();
  if (!pads) return;
  if (!watching) {
    taps_last = pad.buttons;
    watching = !ATARI_VBL_Add(pad_vbl, pad_release);
    return;
  }
  taps_side = !side;
  t = taps[side];
  taps[side] = 0;
  if (!use || !t) {
    if (!use) menu_done = 0;
    return;
  }
  play_pressed = t;
  for (i = 0; i < sizeof(map) / sizeof(map[0]); i++)
    if (t & map[i].button) ATARI_TapButton(map[i].does);
  if (t & XPAD_START) {
    if (!menu_done && !(pad.buttons & XPAD_START)) {
      ATARI_InjectKey(sc_Escape, 1);
      ATARI_InjectKey(sc_Escape, 0);
    }
    menu_done = 0;
  }
}

void ATARI_XpadButtons(void) {
  uint32_t b, pressed;

  sample();
  if (!pads) return;
  b = pad.buttons;
  pressed = watching ? play_pressed : b & ~play_buttons;
  play_buttons = b;
  if (!b && !pressed && !(pad.flags & XPAD_PAD_ANALOG)) return;

  if (b & XPAD_SOUTH) buttonpoll[bt_attack] = true;
  if (b & XPAD_EAST) buttonpoll[bt_use] = true;
  if (b & XPAD_WEST) buttonpoll[bt_strafe] = true;
  if (b & XPAD_NORTH) buttonpoll[bt_run] = true;
  if (b & XPAD_LT) buttonpoll[bt_strafeleft] = true;
  if (b & XPAD_RT) buttonpoll[bt_straferight] = true;
  if (b & XPAD_SELECT) buttonpoll[bt_map] = true;
  if (b & XPAD_L3) buttonpoll[bt_turnaround] = true;
  if (pressed & XPAD_LB) change_weapon(-1);
  if (pressed & XPAD_RB) change_weapon(1);
  if (pressed & XPAD_GUIDE) PausePressed = true;

  /* The d-pad as the arrow keys. A provider sets these bits for the left
   * stick too, so on an axis the stick is pushed along they are its, and
   * ATARI_XpadMove works it in proportion instead. */
  if (!axis(pad.lx)) {
    if (b & XPAD_LEFT) buttonpoll[di_west] = true;
    if (b & XPAD_RIGHT) buttonpoll[di_east] = true;
  }
  if (!axis(pad.ly)) {
    if (b & XPAD_UP) buttonpoll[di_north] = true;
    if (b & XPAD_DOWN) buttonpoll[di_south] = true;
  }

  if (pad.flags & XPAD_PAD_ANALOG) {
    if (pad.ry < -XPAD_PUSHED) buttonpoll[bt_lookup] = true;
    if (pad.ry > XPAD_PUSHED) buttonpoll[bt_lookdown] = true;
    if (pad.rx < -XPAD_PUSHED) buttonpoll[bt_strafeleft] = true;
    if (pad.rx > XPAD_PUSHED) buttonpoll[bt_straferight] = true;
  }
}

/* PollJoystickMove's scaling, from the left stick. */
void ATARI_XpadMove(void) {
  int x, y;

  if (!joystickenabled) JX = JY = 0; /* else PollJoystickMove set them */
  if (!pads) return;
  x = axis(pad.lx);
  y = axis(pad.ly);
  if (x) {
    int jx = ((-x) << 13) + ((-x) << 11);
    if (buttonpoll[bt_run]) jx <<= 1;
    JX += jx;
  }
  if (y) {
    int jy = y << 4;
    if (buttonpoll[bt_run]) jy <<= 1;
    JY += jy;
  }
}

#endif
