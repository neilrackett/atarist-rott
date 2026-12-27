/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/*
 * atari_menubuf.c - the menus' panel on the native build, in place of
 * rt_build.c's textured plane.
 *
 * DOS ROTT draws a menu as the texture of a wall and renders that wall on
 * every refresh: the backdrop, 288 scaled columns, the title, then the
 * whole screen converted, over half a second a cursor step on an 8MHz ST.
 * But at rest the wall is one texel to a pixel, 288x158 at (16, 31), whole
 * groups of 16 pixels. So the panel is kept here as a picture, a row after
 * the other, each drawing call notes the groups it drew on, and a refresh
 * converts those that changed and nothing else.
 *
 * The backdrop with the empty panel on it is a picture too, with its planes
 * as ST Low shows them, kept between menus while the memory is free: a menu
 * coming up is a copy of it, then what is drawn on the panel.
 *
 * The panel turning round between menus (Menuflipspeed over 5) is still
 * rt_build.c's wall (ATARI_MenuTurn).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rt_def.h"
#include "rt_build.h"
#include "_rt_buil.h"
#include "rt_dr_a.h"
#include "rt_draw.h"
#include "rt_main.h"
#include "rt_menu.h"
#include "rt_str.h"
#include "rt_util.h"
#include "rt_vid.h"
#include "rt_view.h"
#include "modexlib.h"
#include "w_wad.h"
#include "z_zone.h"
#include "lumpy.h"
#include "atari_c2p.h"
#include "atari_menubench.h"
#include "atari_menubuf.h"
#include "atari_xpad.h"
#include "memcheck.h"

#define PW TEXTUREW
#define PH TEXTUREHEIGHT
#define PANEL_X 16
#define PANEL_Y 31
#define PGROUPS (PW / 16)

/* y times a width, as a 68000's mulu.w (not __mulsi3) */
#define ROW(y, w) ((unsigned long)(unsigned short)(y) * (unsigned short)(w))

static boolean started;
static boolean turning;             /* SetAlternateMenuBuf to FlipMenuBuf: draw, don't show */
static byte *panel;                 /* the panel, PW x PH */
static byte *turn_tex;              /* the panel before, as the wall's texture (ATARI_MenuTurn) */
static byte *scene;                 /* backdrop and empty panel, 320x200 */
static byte *scene_planes;          /* the same as ST Low shows it, 32000 bytes... */
static unsigned int scene_made;     /* ...with this palette (atari_c2p_picture) */
static char title[40], title_shown[40];

/* A row's groups of 16 pixels, g0 to g1 - 1: drawn on since the last
 * refresh, and since the panel was last empty. */
static byte touch0[PH], touch1[PH];
static byte used0[PH], used1[PH];
static boolean dirty;               /* any of touch0/1, or the title */
static boolean whole;               /* the screen shows something else: all of it */
static unsigned long seen_changes;  /* atari_c2p_changes after our last */
static int string_shade = 16;

int ATARI_MenuActive(void) { return started; }

static void need(const char *what)
{
   if (!started)
      Error("Called %s without menubuf started\n", what);
}

/* The panel drawn on, x to x + w - 1 and y to y + h - 1, clipped. */
static void touch(int x, int y, int w, int h)
{
   int g0, g1;

   if (x < 0) { w += x; x = 0; }
   if (y < 0) { h += y; y = 0; }
   if (x + w > PW) w = PW - x;
   if (y + h > PH) h = PH - y;
   if (w <= 0 || h <= 0)
      return;
   g0 = x >> 4;
   g1 = (x + w + 15) >> 4;
   for (; h > 0; --h, ++y)
   {
      if (touch0[y] > g0) touch0[y] = (byte)g0;
      if (touch1[y] < g1) touch1[y] = (byte)g1;
      if (used0[y] > g0) used0[y] = (byte)g0;
      if (used1[y] < g1) used1[y] = (byte)g1;
   }
   dirty = true;
}

static void untouch(void)
{
   memset(touch0, PGROUPS, sizeof(touch0));
   memset(touch1, 0, sizeof(touch1));
   dirty = false;
}

/* ------------------------------------------------------------------ */
/* The backdrop                                                         */
/* ------------------------------------------------------------------ */

static void hold_scene(void)
{
   if (scene)
      Z_ChangeTag(scene, PU_STATIC);
   else
   {
      const lpic_t *back;
      const byte *plane;

      Z_Malloc(320L * 200, PU_STATIC, &scene);
      scene_made = 0;
      back = (const lpic_t *)W_CacheLumpNum(W_GetNumForName("trilogo"), PU_CACHE, Cvt_lpic_t, 1);
      if (back->width == 320 && back->height == 200)
         atari_columns_to_rows(scene, &back->data, 320, 200);
      else
         memset(scene, 0, 320L * 200);
      plane = W_CacheLumpName(MENUBACKNAME, PU_CACHE, Cvt_patch_t, 1);
      atari_columns_to_rows(scene + ROW(PANEL_Y, 320) + PANEL_X, plane + 8, PW, PH);
   }
   if (scene_planes)
      Z_ChangeTag(scene_planes, PU_STATIC);
   else if (atari_c2p_picture_planes())
   {
      Z_Malloc(32000, PU_STATIC, &scene_planes);
      scene_made = 0;
   }
}

/* Between menus the zone may have them back (it clears the pointers). */
static void release_scene(void)
{
   if (scene)
      Z_ChangeTag(scene, PU_CACHE);
   if (scene_planes)
      Z_ChangeTag(scene_planes, PU_CACHE);
}

/* While there is something else to look at (a title): the backdrop as the
 * first menu wants it, and the font its items are in. */
void ATARI_MenuPrepare(void)
{
   if (started)
      return;
   hold_scene();
   if (scene_planes)
      atari_c2p_picture_make(scene, scene_planes, &scene_made);
   release_scene();
   W_CacheLumpName("newfnt1", PU_CACHE, Cvt_font_t, 1);
}

/* ------------------------------------------------------------------ */
/* Showing it                                                           */
/* ------------------------------------------------------------------ */

/* A column of a letter down rows `pitch` bytes apart: the bytes of src that
 * are not `clear`, through `map`. */
static __inline__ void letter_column(byte *d, const byte *s, int rows, byte clear,
                                     const byte *map, int pitch)
{
   unsigned short n = (unsigned short)(rows - 1);
   unsigned long pix = 0;

   asm volatile(
      "0: move.b  (%[s])+,%[pix]            \n\t"
      "   cmp.b   %[clear],%[pix]           \n\t"
      "   beq.s   1f                        \n\t"
      "   move.b  (%[map],%[pix].w),(%[d])  \n\t"
      "1: adda.l  %[pitch],%[d]             \n\t"
      "   dbra    %[n],0b                   \n\t"
      : [d] "+a"(d), [s] "+a"(s), [n] "+d"(n), [pix] "+d"(pix)
      : [clear] "d"(clear), [map] "a"(map), [pitch] "d"((long)pitch)
      : "memory", "cc");
}

/* Colours as they are. */
static const byte *plain(void)
{
   static byte map[256];
   int i;

   if (!map[1])
      for (i = 1; i < 256; ++i)
         map[i] = (byte)i;
   return map;
}

/* The title over the backdrop, in the chunky screen; its rows. */
static int draw_title(void)
{
   const font_t *font = (const font_t *)W_CacheLumpName("newfnt1", PU_CACHE, Cvt_font_t, 1);
   byte *band = (byte *)bufferofs + ylookup[MENUTITLEY];
   const byte *map = plain();
   const char *c;
   int rows = font->height, w = 0, x;

   if (rows > PANEL_Y - MENUTITLEY)
      rows = PANEL_Y - MENUTITLEY;
   memcpy(band, scene + ROW(MENUTITLEY, 320), ROW(rows, 320));
   for (c = title; *c; ++c)
      w += font->width[(unsigned char)*c - 31];
   x = (320 - w) >> 1;
   for (c = title; *c; ++c)
   {
      const int ch = (unsigned char)*c - 31;
      const byte *src = (const byte *)font + font->charofs[ch];

      for (w = font->width[ch]; w > 0; --w, ++x, src += font->height)
         if (x >= 0 && x < 320)
            letter_column(band + x, src, rows, 0, map, 320);
   }
   strcpy(title_shown, title);
   return rows;
}

void RefreshMenuBuf(int time)
{
   static const byte left[PANEL_Y];   /* the title's rows: all 20 groups */
   static byte right[PANEL_Y];
   unsigned char *out;
   long shown = 0;

   (void)time;
   need("RefreshMenuBuf");
   if (turning)
      return;
   if (seen_changes != atari_c2p_changes)
      whole = true; /* order info, the help page, a palette */
   if (!whole && !dirty)
      return;

   ATARI_MENU_NOTE('U', 0);
   out = ATARI_MenuScreen();
   if (whole)
   {
      int y;

      atari_c2p_picture(out, (byte *)bufferofs, scene, scene_planes, &scene_made);
      memcpy(touch0, used0, sizeof(touch0));
      memcpy(touch1, used1, sizeof(touch1));
      for (y = 0; y < PANEL_Y; ++y)
         right[y] = 20;
      shown += 500 * 8;
   }
   if (whole || strcmp(title, title_shown))
   {
      const int rows = draw_title();

      shown += atari_c2p_rows(out, (byte *)bufferofs, (byte *)bufferofs + ylookup[MENUTITLEY],
                              320, 0, MENUTITLEY, rows, left, right);
   }
   shown += atari_c2p_rows(out, (byte *)bufferofs, panel, PW, PANEL_X, PANEL_Y, PH,
                           touch0, touch1);
   ATARI_HUD_TOUCH();
   untouch();
   whole = false;
   seen_changes = atari_c2p_changes;
   ATARI_MENU_NOTE('F', (shown + 7) >> 3);

   atari_c2p_unblank();
   /* A menu shown while dark (after a death, Died): fade it in. */
   if (atari_c2p_fade_amount())
      atari_c2p_fade(0, 0, 0, 0, ATARI_FADE_VBLS);
}

/* ------------------------------------------------------------------ */
/* Up, down and from one menu to another                                */
/* ------------------------------------------------------------------ */

void SetupMenuBuf(void)
{
   int y;

   if (started)
      return;
   started = true;

   ATARI_MenuTurnSetup(); /* the view is the whole screen, as for DOS */
   hold_scene();
   panel = SafeMalloc((long)PW * PH);
   for (y = 0; y < PH; ++y)
      memcpy(panel + ROW(y, PW), scene + ROW(PANEL_Y + y, 320) + PANEL_X, PW);
   memset(used0, PGROUPS, sizeof(used0));
   memset(used1, 0, sizeof(used1));
   untouch();
   title[0] = title_shown[0] = '\0';
   turning = false;
   whole = true;
   MN_InputStart();
}

void ShutdownMenuBuf(void)
{
   if (!started)
      return;
   started = false;
   if (turn_tex)
   {
      SafeFree(turn_tex);
      turn_tex = NULL;
   }
   SafeFree(panel);
   panel = NULL;
   release_scene();
   if (loadedgame == false)
      SetViewSize(viewsize);
}

void ClearMenuBuf(void)
{
   int y;

   need("ClearMenuBuf");
   for (y = 0; y < PH; ++y)
   {
      const int g0 = used0[y], g1 = used1[y];

      if (g1 <= g0)
         continue;
      memcpy(panel + ROW(y, PW) + (g0 << 4),
             scene + ROW(PANEL_Y + y, 320) + PANEL_X + (g0 << 4), (size_t)((g1 - g0) << 4));
      if (touch0[y] > g0) touch0[y] = (byte)g0;
      if (touch1[y] < g1) touch1[y] = (byte)g1;
      used0[y] = PGROUPS;
      used1[y] = 0;
      dirty = true;
   }
}

void SetMenuTitle(const char *menutitle)
{
   need("SetMenuTitle");
   strncpy(title, menutitle, sizeof(title) - 1);
   dirty = true;
}

/* The panel as the wall's texture: a column after the other. */
static void panel_to_texture(byte *tex)
{
   int x, y;

   for (x = 0; x < PW; ++x)
   {
      const byte *s = panel + x;

      for (y = PH; y > 0; --y, s += PW)
         *tex++ = *s;
   }
}

/* What follows, to FlipMenuBuf, draws the next menu; the screen stays. */
void SetAlternateMenuBuf(void)
{
   need("SetAlternateMenuBuf");
   if (Menuflipspeed > 5 && !turn_tex)
   {
      turn_tex = SafeMalloc((long)PW * PH);
      panel_to_texture(turn_tex);
   }
   turning = true;
}

void FlipMenuBuf(void)
{
   need("FlipMenuBuf");
   if (!turning)
      Error("FlipMenuBuf called without SetAlternateMenuBuf beforehand");
   turning = false;
   if (turn_tex)
   {
      ATARI_MenuTurn(turn_tex, title_shown, title, panel_to_texture);
      SafeFree(turn_tex);
      turn_tex = NULL;
      whole = true;
   }
   RefreshMenuBuf(0);
}

/* ------------------------------------------------------------------ */
/* Drawing on the panel                                                 */
/* ------------------------------------------------------------------ */

static const byte *cached_lump(int num, converter_t cvt)
{
   return (const byte *)W_CacheLumpNum(num, PU_CACHE, cvt, 1);
}

/*
 * A patch's posts, down the panel. Each column is a list of posts: the row
 * it starts at (255: the end), its length, its pixels. `map` recolours
 * them; NULL draws them as they are. With `shade` the patch is a stencil,
 * and what is under it goes through the map.
 */
static void draw_patch(const char *who, int x, int y, int shapenum, const byte *map, boolean shade)
{
   const byte *shape = cached_lump(shapenum, Cvt_patch_t);
   const patch_t *p = (const patch_t *)shape;
   const int left = x - p->leftoffset, top = y - p->topoffset;
   byte *col;
   int i;

   if (left < 0 || left + p->width >= PW)
      Error("%s: x is out of range\n", who);
   if (top < 0 || top + p->height >= PH)
      Error("%s: y is out of range\n", who);

   col = panel + ROW(top, PW) + left;
   for (i = 0; i < p->width; ++i, ++col)
   {
      const byte *src = shape + p->collumnofs[i];
      int offset;

      while ((offset = *src++) != 0xff)
      {
         int n = *src++;
         byte *d = col + ROW(offset, PW);

         if (shade)
         {
            src += n;
            for (; n > 0; --n, d += PW)
               *d = map[*d];
         }
         else if (map)
         {
            for (; n > 0; --n, d += PW)
               *d = map[*src++];
         }
         else
         {
            for (; n >= 4; n -= 4, d += 4 * PW, src += 4)
            {
               d[0] = src[0];
               d[PW] = src[1];
               d[2 * PW] = src[2];
               d[3 * PW] = src[3];
            }
            for (; n > 0; --n, d += PW)
               *d = *src++;
         }
      }
   }
   touch(left, top, p->width, p->height);
}

/*
 * What each intensity of a menu's writing is in `color` (intensitytable,
 * 256 colours an intensity), for the last few colours: a menu has four or
 * five of them.
 */
#define RAMPS 6

static const byte *ramp(int color)
{
   static byte map[RAMPS][256];
   static short have[RAMPS]; /* the colour, from 1 */
   static int next, levels;
   const byte *t;
   byte *m;
   int i;

   for (i = 0; i < RAMPS; ++i)
      if (have[i] == color + 1)
         return map[i];
   if (!levels)
   {
      levels = W_LumpLength(W_GetNumForName("menucmap")) >> 8;
      if (levels > 256)
         levels = 256;
   }
   have[next] = (short)(color + 1);
   m = map[next];
   if (++next == RAMPS)
      next = 0;
   for (t = intensitytable + color, i = 0; i < levels; ++i, t += 256)
      m[i] = *t;
   return m;
}

void DrawMenuBufItem(int x, int y, int shapenum)
{
   need("DrawMenuBufItem");
   draw_patch("DrawMenuBufItem", x, y, shapenum, NULL, false);
}

void DrawIMenuBufItem(int x, int y, int shapenum, int color)
{
   need("DrawIMenuBufItem");
   draw_patch("DrawIMenuBufItem", x, y, shapenum, ramp(color), false);
}

void DrawTMenuBufItem(int x, int y, int shapenum)
{
   need("DrawTMenuBufItem");
   shadingtable = colormap + (25 << 8);
   draw_patch("DrawTMenuBufItem", x, y, shapenum, shadingtable, true);
}

void DrawColoredMenuBufItem(int x, int y, int shapenum, int color)
{
   need("DrawColoredMenuBufItem");
   shadingtable = playermaps[color] + (16 << 8);
   draw_patch("DrawColoredMenuBufItem", x, y, shapenum, shadingtable, false);
}

/* A saved game's picture: a column after the other. */
void DrawMenuBufPicture(int x, int y, const byte *pic, int w, int h)
{
   need("DrawMenuBufPicture");
   if (x < 0 || x + w >= PW)
      Error("DrawMenuBufPicture: x is out of range\n");
   if (y < 0 || y + h >= PH)
      Error("DrawMenuBufPicture: y is out of range\n");
   {
      byte *column = panel + ROW(y, PW) + x;
      int cols;

      for (cols = w; cols > 0; --cols, ++column)
      {
         byte *d = column;
         int n;

         for (n = h; n > 0; --n, d += PW)
            *d = *pic++;
      }
   }
   touch(x, y, w, h);
}

void EraseMenuBufRegion(int x, int y, int width, int height)
{
   const byte *s;
   byte *d;
   int i;

   need("EraseMenuBufRegion");
   if (x < 0 || x + width >= PW)
      Error("EraseMenuBufRegion: x is out of range\n");
   if (y < 0 || y + height >= PH)
      Error("EraseMenuBufRegion: y is out of range\n");
   s = scene + ROW(PANEL_Y + y, 320) + PANEL_X + x;
   d = panel + ROW(y, PW) + x;
   for (i = height; i > 0; --i, s += 320, d += PW)
      memcpy(d, s, (size_t)width);
   touch(x, y, width, height);
}

/* A picture in VGA's four planes: every fourth pixel of all its rows, from
 * the first, then from the second... */
void DrawMenuBufPic(int x, int y, int shapenum)
{
   const pic_t *p;
   const byte *src;
   int plane, yy, xx;

   need("DrawMenuBufPic");
   p = (const pic_t *)cached_lump(shapenum, Cvt_pic_t);
   if (x < 0 || x + (p->width << 2) >= PW)
      Error("DrawMenuBufPic: x is out of range\n");
   if (y < 0 || y + p->height >= PH)
      Error("DrawMenuBufPic: y is out of range\n");
   src = &p->data;
   for (plane = 0; plane < 4; ++plane)
   {
      byte *row = panel + ROW(y, PW) + x + plane;

      for (yy = p->height; yy > 0; --yy, row += PW)
      {
         byte *d = row;

         for (xx = p->width; xx > 0; --xx, d += 4)
            *d = *src++;
      }
   }
   touch(x, y, p->width << 2, p->height);
}

/* What is there, darker or lighter, clipped to the panel. */
static void shade_box(int x, int y, int w, int h, int shade)
{
   byte *row;
   int n;

   shadingtable = colormap + (shade << 8);
   if (y + h > PH)
      h = PH - y;
   row = panel + ROW(y, PW) + x;
   touch(x, y, w, h);
   for (; h > 0; --h, row += PW)
   {
      byte *d = row;

      for (n = w; n > 0; --n, ++d)
         *d = shadingtable[*d];
   }
}

void DrawTMenuBufPic(int x, int y, int shapenum)
{
   const pic_t *p;

   need("DrawTMenuBufPic");
   p = (const pic_t *)cached_lump(shapenum, Cvt_pic_t);
   DrawTMenuBufBox(x, y, p->width << 2, p->height);
}

void DrawTMenuBufBox(int x, int y, int width, int height)
{
   need("DrawTMenuBufBox");
   if (x < 0 || x + width >= PW)
      Error("DrawTMenuBufBox: x is out of range\n");
   if (y < 0 || y + height >= PH)
      Error("DrawTMenuBufBox: y is out of range\n");
   shade_box(x, y, width, height, 25);
}

void DrawTMenuBufHLine(int x, int y, int width, boolean up)
{
   if (x < 0 || x + width >= PW)
      Error("DrawTMenuBufHLine: x is out of range\n");
   if (y < 0)
      Error("DrawTMenuBufHLine: y is out of range\n");
   shade_box(x, y, width, 1, up ? 13 : 25);
}

void DrawTMenuBufVLine(int x, int y, int height, boolean up)
{
   if (x < 0 || x >= PW)
      Error("DrawTMenuBufVLine: x is out of range\n");
   if (y < 0 || y + height >= PH)
      Error("DrawTMenuBufVLine: y is out of range\n");
   shade_box(x, y, 1, height, up ? 13 : 25);
}

/* ------------------------------------------------------------------ */
/* Writing on the panel                                                 */
/* ------------------------------------------------------------------ */

/* The same with `map` for what is there already: a letter as a stencil. */
static void stencil_column(byte *d, const byte *s, int n, const byte *map)
{
   for (; n > 0; --n, d += PW)
      if (*s++)
         *d = map[*d];
}

/* A letter `w` columns wide and `h` high at (x, y), its picture a column
 * after the other, `clear` where there is none of it. Clipped, as the
 * wall's texture ran on into the next column where a row here would run off
 * the panel. */
static void draw_letter(int x, int y, const byte *src, int w, int h, byte clear,
                        const byte *map, boolean stencil)
{
   int n = h;
   byte *d;

   if (y < 0)
   {
      src -= y;
      n += y;
      y = 0;
   }
   if (y + n > PH)
      n = PH - y;
   if (x < 0)
   {
      w += x;
      src -= (long)(short)x * (short)h;
      x = 0;
   }
   if (x + w > PW)
      w = PW - x;
   if (n <= 0)
      return;
   d = panel + ROW(y, PW) + x;
   for (; w > 0; --w, ++d, src += h)
   {
      if (stencil)
         stencil_column(d, src, n, map);
      else
         letter_column(d, src, n, clear, map, PW);
   }
}

static void draw_string(int px, int py, const char *string, const byte *map, boolean shade)
{
   const int ht = CurrentFont->height;
   int x = px, ch;

   while ((ch = (unsigned char)*string++) != 0)
   {
      int width;

      ch -= 31;
      width = CurrentFont->width[ch];
      draw_letter(x, py, (const byte *)CurrentFont + CurrentFont->charofs[ch], width, ht, 0,
                  map, shade);
      x += width;
   }
   PrintX += x - px;
   touch(px, py, x - px, ht);
}

void DrawMenuBufPropString(int px, int py, const char *string)
{
   need("DrawMenuBufPropString");
   draw_string(px, py, string, plain(), false);
}

void DrawTMenuBufPropString(int px, int py, const char *string)
{
   need("DrawTMenuBufPropString");
   shadingtable = colormap + (string_shade << 8);
   draw_string(px, py, string, shadingtable, true);
}

void ATARI_MenuStringShade(int shade)
{
   string_shade = shade;
}

void DrawMenuBufIString(int px, int py, const char *string, int color)
{
   const int ht = IFont->height;
   const byte *map;
   int ch;

   need("DrawMenuBufIString");
   if (color < 0 || color > 255)
      Error("Intensity Color out of range\n");
   map = ramp(color);
   PrintX = px;
   PrintY = py;
   while ((ch = (unsigned char)*string++) != 0)
   {
      int width;

      if (ch == '\t')
      {
         const int in = PrintX - px;
         PrintX = px + in + 20 - in % 20;
         continue;
      }
      ch -= 31;
      width = IFont->width[ch];
      draw_letter(PrintX, py, (const byte *)IFont + IFont->charofs[ch], width, ht, 0xFE,
                  map, false);
      PrintX += width;
   }
   touch(px, py, PrintX - px, ht);
}
