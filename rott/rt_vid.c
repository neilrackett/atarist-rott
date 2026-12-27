/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/*
Copyright (C) 1994-1995 Apogee Software, Ltd.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef DOS
#include <dos.h>
#include <conio.h>
#endif

#include "rt_def.h"
#include "atari_md.h"
#include "atari_c2p.h"
#include "rt_vid.h"
#include "_rt_vid.h"
#include "rt_menu.h"
#include "rt_util.h"
#include "modexlib.h"
#include "profile.h"
#include "watcom.h"
#include "rt_str.h"
#include "rt_draw.h"
#include "rt_in.h"
#include "rt_main.h"
#include "z_zone.h"
#include "lumpy.h"
#include "rt_vh_a.h"
#include "isr.h"
#include "rt_view.h"
#include "cin_efct.h"
#include "w_wad.h"
// MED
#include "memcheck.h"

#if defined(ATARI_NATIVE)
#ifndef ATARI_SKIP_FADES
#define ATARI_SKIP_FADES 1
#endif

#ifndef ATARI_FADE_SCALE
#define ATARI_FADE_SCALE 4
#endif

static int atari_fade_steps(int steps)
{
   int s = steps / ATARI_FADE_SCALE;
   if (s < 1)
      s = 1;
   return s;
}

#endif

//******************************************************************************
//
// GLOBALS
//
//******************************************************************************

byte *updateptr;
unsigned mapwidthtable[64];
unsigned uwidthtable[UPDATEHIGH];
unsigned blockstarts[UPDATEWIDE * UPDATEHIGH];
byte update[UPDATESIZE];
byte palette1[256][3], palette2[256][3];
boolean screenfaded;

//******************************************************************************
//
// LOCALS
//
//******************************************************************************

static byte pixmasks[4] = {1, 2, 4, 8};
static byte leftmasks[4] = {15, 14, 12, 8};
static byte rightmasks[4] = {1, 3, 7, 15};

#if defined(ATARI_NATIVE)
static void VL_PlanarToChunky(byte *destbase, const byte *src, int widthbytes, int height,
                              int dstx, int dsty, int transparent)
{
   int plane_size;
   const byte *p0;
   const byte *p1;
   const byte *p2;
   const byte *p3;
   int row;

   if (widthbytes <= 0 || height <= 0)
      return;

   plane_size = widthbytes * height;
   p0 = src;
   p1 = src + plane_size;
   p2 = src + (plane_size * 2);
   p3 = src + (plane_size * 3);

   for (row = 0; row < height; ++row)
   {
      byte *out = (byte *)(destbase + ylookup[dsty + row] + dstx);
      const byte *s0 = p0 + row * widthbytes;
      const byte *s1 = p1 + row * widthbytes;
      const byte *s2 = p2 + row * widthbytes;
      const byte *s3 = p3 + row * widthbytes;
      int i;

      if (!transparent)
      {
         for (i = widthbytes; i > 0; --i)
         {
            *out++ = *s0++;
            *out++ = *s1++;
            *out++ = *s2++;
            *out++ = *s3++;
         }
         continue;
      }
      for (i = 0; i < widthbytes; ++i)
      {
         byte v0 = s0[i];
         byte v1 = s1[i];
         byte v2 = s2[i];
         byte v3 = s3[i];

         if (v0 != 255)
            out[0] = v0;
         if (v1 != 255)
            out[1] = v1;
         if (v2 != 255)
            out[2] = v2;
         if (v3 != 255)
            out[3] = v3;

         out += 4;
      }
   }
}
#endif

//******************************************************************************
//
// VL_MemToScreen ()
//
//******************************************************************************

void VL_MemToScreen(byte *source, int width, int height, int x, int y)
{
   ATARI_HUD_TOUCH();
#ifdef DOS
   byte *screen, *dest, mask;
   int plane;

   dest = (byte *)(bufferofs + ylookup[y] + (x >> 2));
   //   dest = (byte *)(displayofs+ylookup[y]+(x>>2));
   mask = 1 << (x & 3);

   for (plane = 0; plane < 4; plane++)
   {
      VGAMAPMASK(mask);

      screen = dest;
      for (y = 0; y < height; y++, screen += linewidth, source += width)
         memcpy(screen, source, width);

      mask <<= 1;

      if (mask == 16)
      {
         mask = 1;
         dest++;
      }
   }
#elif defined(ATARI_NATIVE)
   VL_PlanarToChunky(bufferofs, source, width, height, x, y, 0);
#else
   /* TODO please optimize me */

   byte *ptr, *destline;
   int plane, i, j;

   ptr = source;

   for (plane = 0; plane < 4; plane++)
   {
      for (j = 0; j < height; j++)
      {
         destline = (byte *)(bufferofs + ylookup[y + j] + x);

         for (i = 0; i < width; i++)
         {
            //				if (ptr < bufferofs + toplimit) { //bnafix zxcvb
            *(destline + i * 4 + plane) = *ptr++;
            //				}
         }
      }
   }
#endif
}
// bna function start
void VL_MemToScreenClipped(byte *source, int width, int height, int x, int y);
void VL_MemToScreenClipped(byte *source, int width, int height, int x, int y)
{
   ATARI_HUD_TOUCH();
#if defined(ATARI_NATIVE)
   VL_PlanarToChunky(bufferofs, source, width, height, x, y, 1);
#else
   byte *ptr, *destline;
   int plane, i, j; //,toplimit;
   ptr = source;
   for (plane = 0; plane < 4; plane++)
   {
      for (j = 0; j < height; j++)
      {
         destline = (byte *)(bufferofs + ylookup[y + j] + x);
         for (i = 0; i < width; i++)
         {
            if (*ptr != 255)
            {
               *(destline + i * 4 + plane) = *ptr++;
            }
            else
            {
               ptr++;
            }
         }
      }
   }
#endif
}

// copy picture to mem (bufferofs) in doublesize
void VL_MemStrechedToScreen(byte *source, int width, int height, int x, int y)
{
   ATARI_HUD_TOUCH();
#if defined(ATARI_NATIVE)
   {
      int plane_size = width * height;
      const byte *p0 = source;
      const byte *p1 = source + plane_size;
      const byte *p2 = source + (plane_size * 2);
      const byte *p3 = source + (plane_size * 3);
      int row;

      for (row = 0; row < height; ++row)
      {
         byte *out0 = (byte *)(bufferofs + ylookup[y + (row * 2)] + x);
         byte *out1 = (byte *)(bufferofs + ylookup[y + (row * 2) + 1] + x);
         const byte *s0 = p0 + row * width;
         const byte *s1 = p1 + row * width;
         const byte *s2 = p2 + row * width;
         const byte *s3 = p3 + row * width;
         int i;

         for (i = 0; i < width; ++i)
         {
            byte v0 = s0[i];
            byte v1 = s1[i];
            byte v2 = s2[i];
            byte v3 = s3[i];

            out0[0] = v0;
            out0[1] = v0;
            out0[2] = v1;
            out0[3] = v1;
            out0[4] = v2;
            out0[5] = v2;
            out0[6] = v3;
            out0[7] = v3;

            out1[0] = v0;
            out1[1] = v0;
            out1[2] = v1;
            out1[3] = v1;
            out1[4] = v2;
            out1[5] = v2;
            out1[6] = v3;
            out1[7] = v3;

            out0 += 8;
            out1 += 8;
         }
      }
   }
#else
   byte *ptr, *destline, *tmp, *o;
   int plane, i, j;

   tmp = bufferofs;
   ptr = source;

   for (plane = 0; plane < 4; plane++)
   {
      for (j = 0; j < height; j++)
      {
         destline = (byte *)(bufferofs + (iGLOBAL_SCREENWIDTH * j) + ylookup[y + j] + x);
         o = ptr;
         for (i = 0; i < width; i += 1)
         {
            *(destline + i * 4 + plane) = *ptr;
            destline++;
            *(destline + i * 4 + plane) = *ptr++;
         }
         ptr = o;

         destline = (byte *)(bufferofs + iGLOBAL_SCREENWIDTH + (iGLOBAL_SCREENWIDTH * j) + ylookup[y + j] + x);
         for (i = 0; i < width; i += 1)
         {
            *(destline + i * 4 + plane) = *ptr;
            destline++;
            *(destline + i * 4 + plane) = *ptr++;
         }
      }
   }
   bufferofs = tmp;
#endif
}
// bna function end

//*************************************************************************
//
// DrawTiledRegion () - Fills the specified region with a tiled image
//
//*************************************************************************
void DrawTiledRegion(
    int x,
    int y,
    int width,
    int height,
    int offx,
    int offy,
    pic_t *tile)

{
   ATARI_HUD_TOUCH();
   byte *source;
   byte *sourceoff;
   int sourcex;
   int sourcey;
   int sourcewidth;
   int sourceheight;
   int mask;
   int plane;
   int planesize;
   byte *start;
   byte *origdest;
   byte *dest;
   int startoffset;
   int HeightIndex;
   int WidthIndex;
#if defined(ATARI_NATIVE)
   int pixwidth;
#elif defined(__MINT__)
   int tilewidth;
   int row;
   int col;
   int sx;
   int sy;
#endif

#ifdef DOS
   start = (byte *)(bufferofs + (x >> 2) + ylookup[y]);
#else
   start = (byte *)(bufferofs + x + ylookup[y]);
#endif

   source = &tile->data;
   sourcewidth = tile->width;
   sourceheight = tile->height;

#ifdef DOS
   offx >>= 2;
   if (offx >= sourcewidth)
   {
      offx %= sourcewidth;
   }
   if (offy >= sourceheight)
   {
      offy %= sourceheight;
   }

   startoffset = offy * sourcewidth;
   planesize = sourcewidth * sourceheight;

   width >>= 2;

   mask = 1 << (x & 3);
   plane = 4;
   while (plane > 0)
   {
      VGAMAPMASK(mask);

      origdest = start;

      sourcey = offy;
      sourceoff = source + startoffset;
      HeightIndex = height;

      while (HeightIndex--)
      {
         dest = origdest;
         sourcex = offx;
         WidthIndex = width;
         while (WidthIndex--)
         {
            *dest = sourceoff[sourcex];
            dest++;
            sourcex++;
            if (sourcex >= sourcewidth)
            {
               sourcex = 0;
            }
         }

         origdest += iGLOBAL_SCREENBWIDE;

         sourceoff += sourcewidth;
         sourcey++;
         if (sourcey >= sourceheight)
         {
            sourcey = 0;
            sourceoff = source;
         }
      }

      source += planesize;

      mask <<= 1;
      if (mask > 8)
      {
         mask = 1;
      }

      plane--;
   }
#elif defined(__MINT__) && !defined(ATARI_NATIVE)
   // The SDL builds: the sdl branch's version, which also takes offsets
   // below zero.
   if ((width <= 0) || (height <= 0) || (sourcewidth <= 0) || (sourceheight <= 0))
      return;

   tilewidth = sourcewidth << 2;
   planesize = sourcewidth * sourceheight;

   if (offx < 0)
      offx = (tilewidth - ((-offx) % tilewidth)) % tilewidth;
   else if (offx >= tilewidth)
      offx %= tilewidth;

   if (offy < 0)
      offy = (sourceheight - ((-offy) % sourceheight)) % sourceheight;
   else if (offy >= sourceheight)
      offy %= sourceheight;

   for (HeightIndex = 0; HeightIndex < height; ++HeightIndex)
      {
      byte *rowdest = (byte *)(bufferofs + ylookup[y + HeightIndex] + x);

      sy = (offy + HeightIndex) % sourceheight;
      row = sy * sourcewidth;

      for (WidthIndex = 0; WidthIndex < width; ++WidthIndex)
         {
         sx = (offx + WidthIndex) % tilewidth;
         col = sx >> 2;

         rowdest[WidthIndex] = source[(sx & 3) * planesize + row + col];
         }
      }
#elif defined(ATARI_NATIVE)
   {
      // The tile's width of each row from its planes (pixel x of a row is
      // byte x >> 2 of plane x & 3), the rest of the row copies of that, and the rows below
      // the tile's height copies of the rows above: no division or plane
      // sums a pixel, which were 2.3s of a Mega STE for the play screen.
      const int tilewidth = sourcewidth << 2;
      const int planesize = sourcewidth * sourceheight;
      int row;

      if ((width <= 0) || (height <= 0) || (tilewidth <= 0) || (sourceheight <= 0))
         return;
      if (offx >= tilewidth)
         offx %= tilewidth;
      if (offy >= sourceheight)
         offy %= sourceheight;

      for (row = 0; row < height; ++row)
      {
         byte *d = bufferofs + ylookup[y + row] + x;
         const byte *plane[4];
         int tiley, sx, outx, n;

         if (row >= sourceheight)
         {
            memcpy(d, bufferofs + ylookup[y + row - sourceheight] + x, width);
            continue;
         }
         tiley = offy + row;
         if (tiley >= sourceheight)
            tiley -= sourceheight;
         plane[0] = source + tiley * sourcewidth;
         plane[1] = plane[0] + planesize;
         plane[2] = plane[1] + planesize;
         plane[3] = plane[2] + planesize;
         n = (width < tilewidth) ? width : tilewidth;
         for (sx = offx, outx = 0; outx < n; ++outx)
         {
            d[outx] = plane[sx & 3][sx >> 2];
            if (++sx == tilewidth)
               sx = 0;
         }
         while (n < width)
         {
            const int k = (width - n < n) ? width - n : n;
            memcpy(d + n, d, k);
            n += k;
         }
      }
   }
#else
   if (offx >= sourcewidth)
   {
      offx %= sourcewidth;
   }
   if (offy >= sourceheight)
   {
      offy %= sourceheight;
   }

   startoffset = offy * sourcewidth;
   planesize = sourcewidth * sourceheight;

   plane = 4;
   while (plane > 0)
   {
      VGAMAPMASK(mask);

      origdest = start + (4 - plane);

      sourcey = offy;
      sourceoff = source + startoffset;
      HeightIndex = height;

      while (HeightIndex--)
      {
         dest = origdest;
         sourcex = offx;
         WidthIndex = width;
         while (WidthIndex--)
         {
            *dest = sourceoff[sourcex];
            dest += 4;

            sourcex++;
            if (sourcex >= sourcewidth)
            {
               sourcex = 0;
            }
         }

         origdest += iGLOBAL_SCREENWIDTH;

         sourceoff += sourcewidth;
         sourcey++;
         if (sourcey >= sourceheight)
         {
            sourcey = 0;
            sourceoff = source;
         }
      }

      source += planesize;
      plane--;
   }
#endif
}

//******************************************************************************
//
// VWB_DrawPic () - Draws a linear pic and marks the update block
//
//******************************************************************************

void VWB_DrawPic(int x, int y, pic_t *pic)
{
   if (((iGLOBAL_SCREENWIDTH > 320) && !StretchScreen) ||
       VW_MarkUpdateBlock(x, y, x + (pic->width << 2) - 1, y + (pic->height) - 1))
      VL_MemToScreen((byte *)&pic->data, pic->width, pic->height, x, y);
}

//******************************************************************************
//
// VL_Bar () - Draws a bar
//
//******************************************************************************

void VL_Bar(int x, int y, int width, int height, int color)
{
   ATARI_HUD_TOUCH();
#ifdef DOS
   byte *dest;
   byte leftmask, rightmask;
   int midbytes, linedelta;

   leftmask = leftmasks[x & 3];
   rightmask = rightmasks[(x + width - 1) & 3];
   midbytes = ((x + width + 3) >> 2) - (x >> 2) - 2;
   linedelta = linewidth - (midbytes + 1);

   dest = (byte *)(bufferofs + ylookup[y] + (x >> 2));

   if (midbytes < 0)
   {
      // all in one byte
      VGAMAPMASK(leftmask & rightmask);
      while (height--)
      {
         *dest = color;
         dest += linewidth;
      }
      VGAMAPMASK(15);
      return;
   }

   while (height--)
   {
      VGAMAPMASK(leftmask);
      *dest++ = color;

      VGAMAPMASK(15);
      memset(dest, color, midbytes);
      dest += midbytes;

      VGAMAPMASK(rightmask);
      *dest = color;

      dest += linedelta;
   }

   VGAMAPMASK(15);
#else
   byte *dest = (byte *)(bufferofs + ylookup[y] + x);

   while (height--)
   {
      memset(dest, color, width);

      dest += linewidth;
   }
#endif
}

//******************************************************************************
//
// VWB_Bar () - Draws a block and marks the update block
//
//******************************************************************************

void VWB_Bar(int x, int y, int width, int height, int color)
{
   if (((iGLOBAL_SCREENWIDTH > 320) && !StretchScreen) ||
       VW_MarkUpdateBlock(x, y, x + width, y + height - 1))
      VL_Bar(x, y, width, height, color);
}

//******************************************************************************
//
// VL_TBar () - Draws a bar
//
//******************************************************************************

void VL_TBar(int x, int y, int width, int height)
{
   ATARI_HUD_TOUCH();
#ifdef DOS
   byte *dest;
   byte pixel;
   byte readmask;
   byte writemask;
   int w = width;

   while (height--)
   {
      width = w;

      dest = (byte *)(bufferofs + ylookup[y] + (x >> 2));
      readmask = (x & 3);
      writemask = 1 << readmask;

      VGAREADMAP(readmask);
      VGAMAPMASK(writemask);

      while (width--)
      {
         pixel = *dest;

         pixel = *(colormap + (27 << 8) + pixel);

         *dest = pixel;

         writemask <<= 1;
         if (writemask == 16)
         {
            writemask = 1;
            dest++;
         }

         readmask++;
         if (readmask == 4)
            readmask = 0;

         VGAREADMAP(readmask);
         VGAMAPMASK(writemask);
      }

      y++;
   }
#else
   int w = width;

   while (height--)
   {
      byte *dest = (byte *)(bufferofs + ylookup[y] + x);

      width = w;

      while (width--)
      {
         byte pixel = *dest;

         pixel = *(colormap + (27 << 8) + pixel);

         *dest = pixel;

         dest++;
      }

      y++;
   }

#endif
}

//******************************************************************************
//
// VWB_TBar () - Draws a block and marks the update block
//
//******************************************************************************

void VWB_TBar(int x, int y, int width, int height)
{
   if (VW_MarkUpdateBlock(x, y, x + width, y + height - 1))
      VL_TBar(x, y, width, height);
}

//******************************************************************************
//
// VL_Hlin () - Draws a horizontal line
//
//******************************************************************************

void VL_Hlin(unsigned x, unsigned y, unsigned width, unsigned color)
{
   ATARI_HUD_TOUCH();
#ifdef DOS
   unsigned xbyte;
   byte *dest;
   byte leftmask,
       rightmask;
   int midbytes;

   xbyte = x >> 2;
   leftmask = leftmasks[x & 3];
   rightmask = rightmasks[(x + width - 1) & 3];
   midbytes = ((x + width + 3) >> 2) - xbyte - 2;

   dest = (byte *)(bufferofs + ylookup[y] + xbyte);

   if (midbytes < 0)
   {
      // all in one byte
      VGAMAPMASK(leftmask & rightmask);
      *dest = color;
      VGAMAPMASK(15);
      return;
   }

   VGAMAPMASK(leftmask);
   *dest++ = color;

   VGAMAPMASK(15);
   memset(dest, color, midbytes);
   dest += midbytes;

   VGAMAPMASK(rightmask);
   *dest = color;

   VGAMAPMASK(15);
#else
   byte *dest = (byte *)(bufferofs + ylookup[y] + x);

   memset(dest, color, width);
#endif
}

//******************************************************************************
//
// VL_Vlin () - Draws a vertical line
//
//******************************************************************************

void VL_Vlin(int x, int y, int height, int color)
{
   ATARI_HUD_TOUCH();
#ifdef DOS
   byte *dest,
       mask;

   mask = pixmasks[x & 3];
   VGAMAPMASK(mask);

   dest = (byte *)(bufferofs + ylookup[y] + (x >> 2));

   while (height--)
   {
      *dest = color;
      dest += linewidth;
   }

   VGAMAPMASK(15);
#else
   byte *dest = (byte *)(bufferofs + ylookup[y] + x);

   while (height--)
   {
      *dest = color;

      dest += linewidth;
   }
#endif
}

//******************************************************************************
//
// VWB_Hlin () - Draws a horizontal line and marks the update block
//
//******************************************************************************

void VWB_Hlin(int x1, int x2, int y, int color)
{
   if (VW_MarkUpdateBlock(x1, y, x2, y))
      VW_Hlin(x1, x2, y, color);
}

//******************************************************************************
//
// VWB_Vlin () - Draws a vertical line and marks the update block
//
//******************************************************************************

void VWB_Vlin(int y1, int y2, int x, int color)
{
   if (VW_MarkUpdateBlock(x, y1, x, y2))
      VW_Vlin(y1, y2, x, color);
}

//******************************************************************************
//
// VL_THlin ()
//
//******************************************************************************

void VL_THlin(unsigned x, unsigned y, unsigned width, boolean up)
{
#ifdef DOS
   byte *dest;
   byte pixel;
   byte readmask;
   byte writemask;

   readmask = (x & 3);
   writemask = 1 << readmask;

   dest = (byte *)(bufferofs + ylookup[y] + (x >> 2));

   VGAREADMAP(readmask);
   VGAMAPMASK(writemask);

   while (width--)
   {
      pixel = *dest;

      if (up)
         pixel = *(colormap + (13 << 8) + pixel);
      else
         pixel = *(colormap + (27 << 8) + pixel);

      *dest = pixel;

      writemask <<= 1;
      if (writemask == 16)
      {
         writemask = 1;
         dest++;
      }

      readmask++;
      if (readmask == 4)
         readmask = 0;

      VGAREADMAP(readmask);
      VGAMAPMASK(writemask);
   }
#else
   byte *dest = (byte *)(bufferofs + ylookup[y] + x);

   while (width--)
   {
      byte pixel = *dest;

      if (up)
      {
         pixel = *(colormap + (13 << 8) + pixel);
      }
      else
      {
         pixel = *(colormap + (27 << 8) + pixel);
      }

      *dest = pixel;

      dest++;
   }
#endif
}

//******************************************************************************
//
// VL_TVlin ()
//
//******************************************************************************

void VL_TVlin(unsigned x, unsigned y, unsigned height, boolean up)
{
#ifdef DOS
   byte *dest;
   byte pixel;
   byte readmask;
   byte writemask;

   readmask = (x & 3);
   writemask = 1 << readmask;

   dest = (byte *)(bufferofs + ylookup[y] + (x >> 2));

   VGAREADMAP(readmask);
   VGAMAPMASK(writemask);

   while (height--)
   {
      pixel = *dest;

      if (up)
         pixel = *(colormap + (13 << 8) + pixel);
      else
         pixel = *(colormap + (27 << 8) + pixel);

      *dest = pixel;

      dest += linewidth;
   }
#else
   byte *dest = (byte *)(bufferofs + ylookup[y] + x);

   while (height--)
   {
      byte pixel = *dest;

      if (up)
      {
         pixel = *(colormap + (13 << 8) + pixel);
      }
      else
      {
         pixel = *(colormap + (27 << 8) + pixel);
      }

      *dest = pixel;

      dest += linewidth;
   }
#endif
}

//******************************************************************************
//
// VWB_THlin () - Draws a horizontal line and marks the update block
//
//******************************************************************************

void VWB_THlin(int x1, int x2, int y, boolean up)
{
   if (VW_MarkUpdateBlock(x1, y, x2, y))
      VW_THlin(x1, x2, y, up);
}

//******************************************************************************
//
// VWB_TVlin () - Draws a vertical line and marks the update block
//
//******************************************************************************

void VWB_TVlin(int y1, int y2, int x, boolean up)
{
   if (VW_MarkUpdateBlock(x, y1, x, y2))
      VW_TVlin(y1, y2, x, up);
}

/*
================================================================================

            Double buffer management routines

================================================================================
*/

//******************************************************************************
//
// VW_MarkUpdateBlock
//
// Takes a pixel bounded block and marks the tiles in bufferblocks
// Returns 0 if the entire block is off the buffer screen
//
//******************************************************************************

int VW_MarkUpdateBlock(int x1, int y1, int x2, int y2)
{
   ATARI_HUD_TOUCH();
   int x,
       y,
       xt1,
       yt1,
       xt2,
       yt2,
       nextline;
   byte *mark;

   xt1 = x1 >> PIXTOBLOCK;
   yt1 = y1 >> PIXTOBLOCK;

   xt2 = x2 >> PIXTOBLOCK;
   yt2 = y2 >> PIXTOBLOCK;

   if (xt1 < 0)
      xt1 = 0;
   else if (xt1 >= UPDATEWIDE)
      return 0;

   if (yt1 < 0)
      yt1 = 0;
   else if (yt1 > UPDATEHIGH)
      return 0;

   if (xt2 < 0)
      return 0;
   else if (xt2 >= UPDATEWIDE)
      xt2 = UPDATEWIDE - 1;

   if (yt2 < 0)
      return 0;
   else if (yt2 >= UPDATEHIGH)
      yt2 = UPDATEHIGH - 1;

   mark = updateptr + uwidthtable[yt1] + xt1;
   nextline = UPDATEWIDE - (xt2 - xt1) - 1;

   for (y = yt1; y <= yt2; y++)
   {
      for (x = xt1; x <= xt2; x++)
         *mark++ = 1; // this tile will need to be updated

      mark += nextline;
   }

   return 1;
}

//******************************************************************************
//
// VW_UpdateScreen ()
//
//******************************************************************************

void VW_UpdateScreen(void)
{
   VH_UpdateScreen();
}

//===========================================================================

/*
=================
=
= VL_FadeOut
=
= Fades the current palette to the given color in the given number of steps
=
=================
*/

void VL_FadeOut(int start, int end, int red, int green, int blue, int steps)
{
   int i, j, orig, delta;
   byte *origptr, *newptr;

#if defined(ATARI_NATIVE)
   if (ATARI_SKIP_FADES)
   {
      atari_c2p_blank(red, green, blue);
      screenfaded = true;
      return;
   }
   steps = atari_fade_steps(steps);
#elif ATARI_SDL && ATARI_SKIP_FADES
   VL_FillPalette(red, green, blue);
   screenfaded = true;
   return;
#endif

   if (screenfaded)
      return;

   WaitVBL();
   VL_GetPalette(&palette1[0][0]);
   memcpy(palette2, palette1, 768);

   //
   // fade through intermediate frames
   //
   for (i = 0; i < steps; i++)
   {
      origptr = &palette1[start][0];
      newptr = &palette2[start][0];

      for (j = start; j <= end; j++)
      {
         orig = *origptr++;
         delta = red - orig;
         *newptr++ = orig + delta * i / steps;
         orig = *origptr++;
         delta = green - orig;
         *newptr++ = orig + delta * i / steps;
         orig = *origptr++;
         delta = blue - orig;
         *newptr++ = orig + delta * i / steps;
      }

      WaitVBL();
      VL_SetPalette(&palette2[0][0]);
   }

   //
   // final color
   //
   VL_FillPalette(red, green, blue);

   screenfaded = true;
}

/*
=================
=
= VL_FadeToColor
=
= Fades the current palette to the given color in the given number of steps
=
=================
*/

void VL_FadeToColor(int time, int red, int green, int blue)
{
   int i, j, orig, delta;
   byte *origptr, *newptr;
   int dmax, dmin;

#if defined(ATARI_NATIVE)
   if (ATARI_SKIP_FADES)
   {
#if ATARI_MD_RENDER
      if (ATARI_MD_Active())
      {
         // With the Multi-device drawing the view, the scene can go on as
         // the colour registers fade (no palette to reduce each step).
         dmax = (maxshade << 16) / time;
         dmin = (minshade << 16) / time;
         CalcTics();
         for (i = 0; i < time; i += tics)
         {
            atari_c2p_fade(red, green, blue, (16 * i) / time, 0);
            maxshade = (dmax * (time - i)) >> 16;
            minshade = (dmin * (time - i)) >> 16;
            ThreeDRefresh();
            CalcTics();
         }
         atari_c2p_fade(red, green, blue, 16, 0);
         screenfaded = true;
         return;
      }
#endif
      atari_c2p_blank(red, green, blue);
      screenfaded = true;
      return;
   }
   time = atari_fade_steps(time);
   if (time < 1)
      time = 1;
#elif ATARI_SDL && ATARI_SKIP_FADES
   VL_FillPalette(red >> 2, green >> 2, blue >> 2);
   screenfaded = true;
   return;
#endif

   if (screenfaded)
      return;

   WaitVBL();
   VL_GetPalette(&palette1[0][0]);
   memcpy(palette2, palette1, 768);

   dmax = (maxshade << 16) / time;
   dmin = (minshade << 16) / time;
   //
   // fade through intermediate frames
   //
   for (i = 0; i < time; i += tics)
   {
      origptr = &palette1[0][0];
      newptr = &palette2[0][0];

      for (j = 0; j <= 255; j++)
      {
         orig = *origptr++;
         delta = ((red >> 2) - orig) << 16;
         *newptr++ = orig + FixedMul(delta / time, i);
         orig = *origptr++;
         delta = ((green >> 2) - orig) << 16;
         *newptr++ = orig + FixedMul(delta / time, i);
         orig = *origptr++;
         delta = ((blue >> 2) - orig) << 16;
         *newptr++ = orig + FixedMul(delta / time, i);
      }

      maxshade = (dmax * (time - i)) >> 16;
      minshade = (dmin * (time - i)) >> 16;
      WaitVBL();
      VL_SetPalette(&palette2[0][0]);
      ThreeDRefresh();
      CalcTics();
   }

   //
   // final color
   //
   VL_FillPalette(red >> 2, green >> 2, blue >> 2);

   screenfaded = true;
}

/*
=================
=
= VL_FadeIn
=
=================
*/

void VL_FadeIn(int start, int end, byte *palette, int steps)
{
   int i, j, delta;

#if defined(ATARI_NATIVE)
   if (ATARI_SKIP_FADES)
   {
      VL_SetPalette(palette);
      VW_UpdateScreen();
      // Dark after a fade of the colour registers (Died): fade back in.
      if (atari_c2p_fade_amount())
         atari_c2p_fade(0, 0, 0, 0, ATARI_FADE_VBLS);
      screenfaded = false;
      return;
   }
   steps = atari_fade_steps(steps);
#elif ATARI_SDL && ATARI_SKIP_FADES
   VL_SetPalette(palette);
   VW_UpdateScreen();
   screenfaded = false;
   return;
#endif

   WaitVBL();
   VL_GetPalette(&palette1[0][0]);

   memcpy(&palette2[0][0], &palette1[0][0], sizeof(palette1));

   start *= 3;
   end = end * 3 + 2;

   //
   // fade through intermediate frames
   //
   for (i = 0; i < steps; i++)
   {
      for (j = start; j <= end; j++)
      {
         delta = palette[j] - palette1[0][j];
         palette2[0][j] = palette1[0][j] + delta * i / steps;
      }

      WaitVBL();
      VL_SetPalette(&palette2[0][0]);
   }

   //
   // final color
   //
   VL_SetPalette(palette);
   VW_UpdateScreen();
   screenfaded = false;
}

//******************************************************************************
//
// SwitchPalette
//
//******************************************************************************

void SwitchPalette(byte *newpal, int steps)
{
   byte *temp;

   VL_FadeOut(0, 255, 0, 0, 0, steps >> 1);

   temp = bufferofs;
   bufferofs = displayofs;
   VL_Bar(0, 0, 320, 200, 0);
   bufferofs = temp;

   VL_FadeIn(0, 255, newpal, steps >> 1);
}

#if 0

/*
=================
=
= VL_TestPaletteSet
=
= Sets the palette with outsb, then reads it in and compares
= If it compares ok, fastpalette is set to true.
=
=================
*/

void VL_TestPaletteSet (void)
{
   int   i;

   for (i=0;i<768;i++)
      palette1[0][i] = i;

   fastpalette = true;
   VL_SetPalette (&palette1[0][0]);
   VL_GetPalette (&palette2[0][0]);
   if (_fmemcmp (&palette1[0][0],&palette2[0][0],768))
      fastpalette = false;
}


/*
==================
=
= VL_ColorBorder
=
==================
*/

void VL_ColorBorder (int color)
{
   _AH=0x10;
   _AL=1;
   _BH=color;
   geninterrupt (0x10);
   bordercolor = color;
}

#endif

//==========================================================================

//****************************************************************************
//
// VL_DecompressLBM ()
//
// LIMITATIONS - Only works with 320x200!!!
//
//****************************************************************************

void VL_DecompressLBM(lbm_t *lbminfo, boolean flip)
{
   int count;
   byte b, rept;
   byte *source = (byte *)&lbminfo->data;
   byte *buf;
   int ht = lbminfo->height;
   byte pal[768];

   EnableScreenStretch();

   memcpy(&pal[0], lbminfo->palette, 768);

   VL_NormalizePalette(&pal[0]);

   VW_MarkUpdateBlock(0, 0, 320, 200);

   buf = (byte *)bufferofs;

#if defined(ATARI_NATIVE)
   // VL_FadeIn shows it, in its own colours: not first in the last picture's.
   flip = false;
   VL_FadeOut(0, 255, 0, 0, 0, 10);
#endif

   while (ht--)
   {
      count = 0;

      do
      {
         rept = *source++;

         if (rept > 0x80)
         {
            rept = (rept ^ 0xff) + 2;
            b = *source++;
            memset(buf, b, rept);
            buf += rept;
         }
         else if (rept < 0x80)
         {
            rept++;
            memcpy(buf, source, rept);
            buf += rept;
            source += rept;
         }
         else
            rept = 0; // rept of 0x80 is NOP

         count += rept;

      } while (count < lbminfo->width);
      if (iGLOBAL_SCREENWIDTH > 320)
      {
         buf += (iGLOBAL_SCREENWIDTH - 320); // eg 800 - 320)
      }
   }

   if (flip == true)
      VW_UpdateScreen();

   VL_FadeIn(0, 255, &pal[0], 15);
}

//****************************************************************************
//
// SetBorderColor
//
//****************************************************************************

void SetBorderColor(int color)
{
#if defined(ATARI_NATIVE) && ATARI_MD_RENDER
   // MD/ROTT: the border is inside the view, which the Multi-device draws.
   if (ATARI_MD_Active())
   {
      ATARI_MD_Border(color);
      return;
   }
#endif
#if defined(ATARI_NATIVE)
   {
      byte *row = (byte *)bufferofs;
      int y;

      atari_unpair_view();
      for (y = 0; y < viewheight; y++, row += iGLOBAL_SCREENWIDTH)
      {
         if (y < 5 || y >= viewheight - 5)
            memset(row, color, viewwidth);
         else
         {
            row[0] = row[1] = row[2] = row[3] = row[4] = (byte)color;
            memset(row + viewwidth - 5, color, 5);
         }
      }
      return;
   }
#endif
   // bna section start

   byte *cnt, *Ycnt, *b;

   b = (byte *)bufferofs;

   // color 56 could be used

   // paint top red line
   for (cnt = b; cnt < b + viewwidth; cnt++)
   {
      for (Ycnt = cnt; Ycnt < cnt + (5 * iGLOBAL_SCREENWIDTH); Ycnt += iGLOBAL_SCREENWIDTH)
      {
         *Ycnt = color;
      }
   }
   // paint left red line
   for (cnt = b; cnt < b + 5; cnt++)
   {
      for (Ycnt = cnt; Ycnt < cnt + (viewheight * iGLOBAL_SCREENWIDTH); Ycnt += iGLOBAL_SCREENWIDTH)
      {
         *Ycnt = color;
      }
   }
   // paint right red line
   for (cnt = b + (viewwidth - 5); cnt < b + viewwidth; cnt++)
   {
      for (Ycnt = cnt; Ycnt < cnt + (viewheight * iGLOBAL_SCREENWIDTH); Ycnt += iGLOBAL_SCREENWIDTH)
      {
         *Ycnt = color;
      }
   }
   // paint lower red line
   for (cnt = b + ((viewheight - 5) * iGLOBAL_SCREENWIDTH); cnt < b + ((viewheight - 5) * iGLOBAL_SCREENWIDTH) + viewwidth; cnt++)
   {
      for (Ycnt = cnt; Ycnt < b + (viewheight * iGLOBAL_SCREENWIDTH); Ycnt += iGLOBAL_SCREENWIDTH)
      {
         *Ycnt = color;
      }
   }
   // bna section end

#ifdef DOS
   inp(STATUS_REGISTER_1);
   outp(ATR_INDEX, 0x31);
   outp(ATR_INDEX, color);
#endif
}

//****************************************************************************
//
// SetBorderColorInterrupt
//
//****************************************************************************

void SetBorderColorInterrupt(int color)
{
#ifdef DOS
   union REGS regs;

   regs.w.ax = 0x1001;
   regs.w.bx = color << 8;
   int386(0x10, &regs, &regs);
#else
   STUB_FUNCTION;
#endif
}

//****************************************************************************
//
// VL_DrawPostPic
//
//****************************************************************************

void VL_DrawPostPic(int lumpnum)
{
   ATARI_HUD_TOUCH();
   DrawPostPic(lumpnum);
   VW_MarkUpdateBlock(0, 0, 319, 199);
}

//****************************************************************************
//
// VL_DrawLine
//
//****************************************************************************

void VL_DrawLine(int x1, int y1, int x2, int y2, byte color)
{
   int dx;
   int dy;
   int xinc;
   int yinc;
   int count;

   dx = (x2 - x1);
   dy = (y2 - y1);
   if (abs(dy) >= abs(dx))
   {
      count = abs(dy);
      yinc = (dy << 16) / count;
      if (dy == 0)
      {
         return;
      }
      else
      {
         xinc = (dx << 16) / count;
      }
   }
   else
   {
      count = abs(dx);
      xinc = (dx << 16) / count;
      if (dx == 0)
      {
         return;
      }
      else
      {
         yinc = (dy << 16) / count;
      }
   }
   x1 <<= 16;
   y1 <<= 16;
   while (count > 0)
   {
#ifdef DOS
      VGAWRITEMAP((x1 >> 16) & 3);
      *((byte *)bufferofs + (x1 >> 18) + (ylookup[y1 >> 16])) = color;
#else
      *((byte *)bufferofs + (x1 >> 16) + (ylookup[y1 >> 16])) = color;
#endif
      x1 += xinc;
      y1 += yinc;
      count--;
   }
}

//******************************************************************************
//
// DrawXYPic
//
//******************************************************************************

void DrawXYPic(int x, int y, int shapenum)
{
   byte *buffer;
   byte *buf;
   int xx, yy;
   int plane;
   byte *src;
   pic_t *p;

   p = (pic_t *)W_CacheLumpNum(shapenum, PU_CACHE, Cvt_pic_t, 1);

   if ((x < 0) || ((x + (p->width << 2)) >= 320))
      Error("DrawXYPic: x is out of range\n");
   if ((y < 0) || ((y + p->height) >= 200))
      Error("DrawXYPic: y is out of range\n");

#ifdef DOS
   buffer = (byte *)bufferofs + (x >> 2) + ylookup[y];
#else
   buffer = (byte *)bufferofs + ylookup[y];
#endif

   src = (byte *)&p->data;

   for (plane = x; plane < x + 4; plane++)
   {
      VGAWRITEMAP((plane & 3));
      for (yy = 0; yy < p->height; yy++)
      {
         buf = buffer + ylookup[yy];
         for (xx = 0; xx < p->width; xx++, buf++)
#ifdef DOS
            *(buf) = *(src++);
#else
            *(buf + plane + xx * 4) = *(src++);
#endif
      }
   }
}
