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
// RT_FLOOR.C

#ifdef DOS
#include <conio.h>
#endif

#include "rt_def.h"
#include "watcom.h"
#include "rt_floor.h"
#include "rt_fc_a.h"
#include "_rt_floo.h"
#include "rt_draw.h"
#include "rt_util.h"
#include "engine.h"
#include "rt_main.h"
#include "w_wad.h"
#include "z_zone.h"
#include "rt_view.h"
#include "rt_ted.h"
#include "rt_cfg.h"
#include "rt_actor.h"
#include <string.h>
#include "isr.h"
#include "modexlib.h"
#include "rt_playr.h"
#include "rt_sound.h"
#include "rt_rand.h"
//MED
#include "memcheck.h"

/*
=============================================================================

Global Variables                                                                                                                                 GLOBAL VARIABLES

=============================================================================
*/

int      sky;
int		mr_rowofs;
int		mr_count;
int		mr_xstep;
int		mr_ystep;
int		mr_xfrac;
int		mr_yfrac;
byte *   mr_dest;
byte *   mr_src;

/*
==================
=
= Local Variables
=
==================
*/

static byte     *floor;
static byte     *ceiling;
//static int xstarts[MAXVIEWHEIGHT];
static int xstarts[600];//set to max hight res
static byte * skysegs[MAXSKYSEGS];
static byte * skydata[MAXSKYDATA];
static int      horizonheight;
static int      centerskypost;
static int      oldsky=-1;
#if defined(ATARI_NATIVE)
static byte     plaincolour[2];    // floor and ceiling (FlatAverage)
static boolean  plainknown=false;  // are this level's
#endif
#if defined(ATARI_NATIVE) && ATARI_MD_RENDER
static int      md_skytop, md_skybottom, md_floornum, md_ceilingnum;
#endif


//bna fixit skyerror by 800x600 clouds not big enough

void DrawSky( void )
{

   byte * src;
   int dest;
//   int plane;
   int height;
//   int height2;
   int ang;
   int angle;
   int ofs;

   angle=viewangle;

   if ((fog==0) && (lightning==true))
      shadingtable=colormap+((basemaxshade-6-lightninglevel)<<8);
   else
      shadingtable=colormap+(1<<12);

   ofs=(((maxheight)-(player->z))>>3)+(centery-(viewheight>>1));
   if (ofs>centerskypost)
      {
      ofs=centerskypost;
      }
   else if (((centerskypost-ofs)+viewheight)>1799)
      {
      ofs=-(1799-(centerskypost+viewheight));
      }
//ofs=centerskypost;
#if defined(ATARI_NATIVE) && ATARI_LOWDETAIL_FLATS
   if (doublestep>0)
      {
      /* Low detail, as DOS ROTT draws the sky (the DOS branch below): a
       * column for each pair, the taller of their clips, the left one's
       * angle, both pixels from one fetch (atari_col.S). */
      extern void atari_col_sky2(byte *dest, const byte *src, const byte *shade, long count);
      for (dest=0;dest<viewwidth;dest+=2)
         {
         int height2;
         height=posts[dest].ceilingclip;
         height2=posts[dest+1].ceilingclip;
         if (height<height2)
            height=height2;
         if (height<=0)
            continue;
         ang=(angle+pixelangle[dest])&(FINEANGLES-1);
         src=skysegs[ang]-ofs;
         if (iGLOBAL_SCREENWIDTH == 320)
            atari_col_sky2((byte *)bufferofs + dest,src,shadingtable,height);
         else
            {
            DrawSkyPost((byte *)bufferofs + dest,src,height);
            DrawSkyPost((byte *)bufferofs + dest + 1,src,height);
            }
         }
      }
   else
#endif
#ifdef DOS
   if (doublestep>0)
      {
#ifdef DOS
      for (plane=0;plane<4;plane+=2)
#endif
         {
#ifdef DOS
         VGAMAPMASK((1<<plane)+(1<<(plane+1)));
         for (dest=plane;dest<viewwidth;dest+=4)
#else
         for (dest=0;dest<viewwidth;dest+=2)
#endif
            {
            height=posts[dest].ceilingclip;
            height2=posts[dest+1].ceilingclip;
            if (height<height2)
               height=height2;
            if (height<=0)
               continue;
            ang=(angle+pixelangle[dest])&(FINEANGLES-1);
            src=skysegs[ang]-ofs;
#ifdef DOS
            DrawSkyPost((byte *)bufferofs + (dest>>2),src,height);
#else
	/* TODO: this isn't right since it's not really optimized */
            DrawSkyPost((byte *)bufferofs + dest,src,height);
            DrawSkyPost((byte *)bufferofs + dest + 1,src,height);
#endif
            }
         }
      }
   else
#endif
      {
#ifdef DOS
      for (plane=0;plane<4;plane++)
#endif
         {
#ifdef DOS
         VGAWRITEMAP(plane);
         for (dest=plane;dest<viewwidth;dest+=4)
#else
         for (dest=0;dest<viewwidth;dest++)
#endif
            {
            if ((height=posts[dest].ceilingclip)<=0)
               continue;
            ang=(angle+pixelangle[dest])&(FINEANGLES-1);
            src=skysegs[ang]-ofs;
#ifdef DOS
            DrawSkyPost((byte *)bufferofs + (dest>>2),src,height);
#else
            DrawSkyPost((byte *)bufferofs + dest,src,height);
#endif
            }
         }
      }
}

/*
===================
=
= DrawFullSky
=
===================
*/
void DrawFullSky( void )
{

   byte * src;
   int dest;
   int plane;
   int ang;
   int angle;
   int ofs;

   angle=viewangle;

   if ((fog==0) && (lightning==true))
      shadingtable=colormap+((basemaxshade-5-lightninglevel)<<8);
   else
      shadingtable=colormap+(1<<12);

   ofs=(((maxheight)-(player->z))>>3)+(centery-(viewheight>>1));
   if (ofs>centerskypost)
      {
      ofs=centerskypost;
      }
   else if (((centerskypost-ofs)+viewheight)>599)
      {
      ofs=-(599-(centerskypost+viewheight));
      }

   bufferofs+=screenofs;

#ifdef DOS
   for (plane=0;plane<4;plane++)
#endif
      {
#ifdef DOS
      VGAWRITEMAP(plane);
      for (dest=plane;dest<viewwidth;dest+=4)
#else
      for (dest=0;dest<viewwidth;dest++)
#endif
         {
         ang=(angle+pixelangle[dest])&(FINEANGLES-1);
         src=skysegs[ang]-ofs;
#ifdef DOS
         DrawSkyPost((byte *)bufferofs + (dest>>2),src,viewheight);
#else
         DrawSkyPost((byte *)bufferofs + dest,src,viewheight);
#endif
         }
      }

   bufferofs-=screenofs;
}

/*
===================
=
= MakeSkyTile
=
===================
*/
void MakeSkyTile (byte * tile)
{
   int i,j;
   int srcstep;
   int src;

   srcstep=200<<10;
   for (i=0;i<64;i++)
      {
      src=0;
      for (j=0;j<64;j++)
         {
         *(tile + (i<<6) + j)=*(skysegs[(i<<2)]+(src>>16));
         src+=srcstep;
         }
      }
}

/*
===================
=
= MakeSkyData
=
===================
*/
void MakeSkyData ( void )
{
   byte * temp;
   byte * ptr;
   int c;

   temp=SafeMalloc(256*800);

   ptr=temp;

   for (c=0;c<256;c++)
      {

      memcpy(ptr,skydata[1]+(c*200),200);
      ptr+=200;
 
      memcpy(ptr,skydata[0]+(c*200),200);
      ptr+=200;

      //memcpy(ptr,skydata[1]+(c*200),200);
      //ptr+=200;
      //memcpy(ptr,skydata[0]+(c*200),200);
      //ptr+=200;
      }
   skydata[0]=temp;
}

/*
===================
=
= GetFloorCeilingLump
=
===================
*/

int GetFloorCeilingLump ( int num )
{
   int lump;

   switch (num)
      {
      case 1:
         lump=W_GetNumForName("FLRCL1\0");
         break;
      case 2:
         lump=W_GetNumForName("FLRCL2\0");
         break;
      case 3:
         lump=W_GetNumForName("FLRCL3\0");
         break;
      case 4:
         lump=W_GetNumForName("FLRCL4\0");
         break;
      case 5:
         lump=W_GetNumForName("FLRCL5\0");
         break;
      case 6:
         lump=W_GetNumForName("FLRCL6\0");
         break;
      case 7:
         lump=W_GetNumForName("FLRCL7\0");
         break;
      case 8:
         lump=W_GetNumForName("FLRCL8\0");
         break;
      case 9:
         lump=W_GetNumForName("FLRCL9\0");
         break;
      case 10:
         lump=W_GetNumForName("FLRCL10\0");
         break;
      case 11:
         lump=W_GetNumForName("FLRCL11\0");
         break;
      case 12:
         lump=W_GetNumForName("FLRCL12\0");
         break;
      case 13:
         lump=W_GetNumForName("FLRCL13\0");
         break;
      case 14:
         lump=W_GetNumForName("FLRCL14\0");
         break;
      case 15:
         lump=W_GetNumForName("FLRCL15\0");
         break;
      case 16:
         lump=W_GetNumForName("FLRCL16\0");
         break;
      default:
         Error("Illegal Floor/Ceiling Tile = %d\n",num);
         break;
      }
   return lump;
}

/*
===================
=
= SkyExists
=
===================
*/

boolean SkyExists (void)
{
   if (MAPSPOT(1,0,0) >= 234)
      {
      return true;
      }
   else
      {
      return false;
      }

}

/*
===================
=
= SetPlaneViewSize
=
===================
*/

void SetPlaneViewSize (void)
{
   int      x;
   int      i;
   int      s;
   int      floornum;
   int      ceilingnum;
   int      skytop;
   int      skybottom;

   sky=0;

   if (oldsky>0)
      {
      SafeFree(skydata[0]);
      oldsky=-1;
      }

   lightning=false;

	if (MAPSPOT(1,0,0) >= 234)
    {
    word crud;
	 sky = (MAPSPOT(1,0,0) - 233);
    if ((sky<1) || (sky>6))
       Error("Illegal Sky Tile = %d\n",sky);
    ceilingnum=1;
	 crud=(word)MAPSPOT(1,0,1);
	 if ((crud>=90) && (crud<=97))
	    horizonheight=crud-89;
    else if ((crud>=450) && (crud<=457))
		 horizonheight=crud-450+9;
	 else
       Error("You must specify a valid horizon height sprite icon over the sky at (2,0) on map %d\n",gamestate.mapon);

    // Check for lightnign icon

	 crud=(word)MAPSPOT(4,0,1);
	 if (crud==377)
       lightning=true;
    }
	else
	 ceilingnum = MAPSPOT(1,0,0)-197;

	floornum = MAPSPOT(0,0,0)-(179);

   floornum = GetFloorCeilingLump ( floornum );
   //ceilingnum = GetFloorCeilingLump ( ceilingnum );

   floor = W_CacheLumpNum(floornum,PU_LEVELSTRUCT, Cvt_patch_t, 1);
   floor +=8;
#if defined(ATARI_NATIVE)
   plainknown = false;
#endif
#if defined(ATARI_NATIVE) && ATARI_MD_RENDER
   md_floornum = floornum;
   md_ceilingnum = 0;
#endif

   if (sky==0)  // Don't cache in if not used
      {
      ceilingnum = GetFloorCeilingLump ( ceilingnum );
      ceiling = W_CacheLumpNum(ceilingnum,PU_LEVELSTRUCT, Cvt_patch_t, 1);
      ceiling +=8;
#if defined(ATARI_NATIVE) && ATARI_MD_RENDER
      md_ceilingnum = ceilingnum;
#endif
      } else {
      	ceiling = NULL;
      }

	s = W_GetNumForName("SKYSTART");

   switch (sky)
      {
      case 1:
         skytop=s+1;
         skybottom=s+2;
         break;
      case 2:
         skytop=s+3;
         skybottom=s+4;
         break;
      case 3:
         skytop=s+5;
         skybottom=s+6;
         break;
      case 4:
         skytop=s+7;
         skybottom=s+8;
         break;
      case 5:
         skytop=s+9;
         skybottom=s+10;
         break;
      case 6:
         skytop=s+11;
         skybottom=s+12;
         break;
      }
#if defined(ATARI_NATIVE) && ATARI_MD_RENDER
      md_skytop = (sky != 0) ? skytop : 0;
      md_skybottom = (sky != 0) ? skybottom : 0;
#endif
      if (sky!=0)
         {
         skydata[0]=W_CacheLumpNum(skytop,PU_STATIC, CvtNull, 1);
         skydata[1]=W_CacheLumpNum(skybottom,PU_STATIC, CvtNull, 1);
         centerskypost=MINSKYHEIGHT-(horizonheight*6);
         oldsky=sky;
         MakeSkyData();
         W_CacheLumpNum(skytop,PU_CACHE, CvtNull, 1);
         W_CacheLumpNum(skybottom,PU_CACHE, CvtNull, 1);
         x=511;
         for (i=0;i<MAXSKYSEGS;i++)
            {
            skysegs[i]=skydata[0]+((x>>1)*400)+centerskypost;
            x--;
            if (x==-1)
               {
               x=511;
               }
            } /* endfor */
         }
}

#if defined(ATARI_NATIVE) && ATARI_MD_RENDER
/* MD/ROTT: what SetPlaneViewSize chose, for the level snapshot. Returns
 * non-zero when the level has a sky. */
int ATARI_MD_SkyInfo(int *top, int *bottom, int *center, int *floorlump,
                     int *ceilinglump)
{
   *top = md_skytop;
   *bottom = md_skybottom;
   *center = centerskypost;
   *floorlump = md_floornum;
   *ceilinglump = md_ceilingnum;
   return sky != 0;
}
#endif

/*
==========================
=
= SetFCLightLevel
=
==========================
*/
void SetFCLightLevel (int height)
{
   int i;

	if (MISCVARS->GASON==1)
      {
		shadingtable=greenmap+(MISCVARS->gasindex<<8);
      return;
      }
   if (fulllight)
      {
      shadingtable=colormap+(1<<12);
      return;
      }
   if (fog)
      {
      i=(height>>normalshade)+minshade;
      if (i>maxshade) i=maxshade;
      shadingtable=colormap+(i<<8);
      }
   else
      {
      i=maxshade-(height>>normalshade);
      if (i<minshade) i=minshade;
      shadingtable=colormap+(i<<8);
      }
}



#if defined(ATARI_NATIVE)
/* A row's arithmetic on a 68000, without libgcc. Only the low 18 bits of a
 * product reach the texel's position (7.9, after a shift of 2), so its low
 * 32 bits do for FixedMulShift's 64; and a divisor under 65536 takes one
 * divu.w, or two where the quotient is over 16 bits. The same bits. */
static __inline__ unsigned int RowMul (unsigned int a, unsigned int b)
{
   unsigned int t = a, u = b;
   __asm__ (
      "swap   %0\n\t"
      "mulu.w %2,%0\n\t"          /* a's top word by b's low */
      "swap   %1\n\t"
      "mulu.w %3,%1\n\t"          /* b's top by a's low */
      "add.w  %1,%0\n\t"
      "swap   %0\n\t"
      "clr.w  %0\n\t"
      "move.w %3,%1\n\t"
      "mulu.w %2,%1\n\t"
      "add.l  %1,%0"
      : "=&d" (t), "=&d" (u) : "d" (b), "d" (a), "0" (t), "1" (u) : "cc");
   return t;
}

static __inline__ int RowDiv (int a, int b)
{
   unsigned int n, q;
   if ((unsigned int)(b-1) >= 65535)
      return a/b;
   n = a<0 ? -(unsigned int)a : (unsigned int)a;
   if ((n>>16) < (unsigned int)b)
      {
      __asm__ ("divu.w %1,%0" : "+d" (n) : "d" (b) : "cc");
      q = (unsigned short)n;
      }
   else
      {
      unsigned int h = n>>16;
      __asm__ ("divu.w %1,%0" : "+d" (h) : "d" (b) : "cc");
      q = h<<16;
      n = (h&0xffff0000) | (n&0xffff);
      __asm__ ("divu.w %1,%0" : "+d" (n) : "d" (b) : "cc");
      q |= (unsigned short)n;
      }
   return a<0 ? -(int)q : (int)q;
}

/* On a 68020 or later, low detail's rows take their colours from a table of
 * words, each colour in both bytes: one store a pair (atari_row2w). A light
 * level's is made the first time a row wants it. */
extern unsigned char atari_cpu_l32;
extern void atari_row2 (long pairs, byte *dest, const byte *flat,
                        const byte *shade, unsigned long frac,
                        unsigned long step);
extern void atari_row2w (long pairs, byte *dest, const byte *flat,
                         const unsigned short *shade, unsigned long frac,
                         unsigned long step);

static const unsigned short * RowWords (void)
{
   static unsigned short words[32][256];
   static byte made[32];
   unsigned long level = (unsigned long)(shadingtable-colormap);
   if (!atari_cpu_l32 || level >= 32*256)
      return NULL;
   level >>= 8;
   if (!made[level])
      {
      int i;
      for (i=0;i<256;i++)
         words[level][i] = (unsigned short)(shadingtable[i]*0x101);
      made[level] = 1;
      }
   return words[level];
}

/* "Floor and ceiling" off: a row is one colour, its flat's average, lit by
 * distance if the flat would be. (ROTT's own is a fixed colour for each and
 * no sky, RefreshClear.) The averages are worked out when a level's first
 * plain row wants them (plainknown). */
static byte FlatAverage (const byte * flat)
{
   unsigned short count[256];
   unsigned long sum[3] = {0,0,0};
   const byte * pal = origpal;
   int i,j;

   memset(count,0,sizeof(count));
   for (i=0;i<128*128;i++)
      count[flat[i]]++;
   for (i=0;i<256;i++,pal+=3)
      if (count[i])
         for (j=0;j<3;j++)
            sum[j] += (unsigned long)count[i]*(unsigned short)pal[j];
   return BestColor((int)((sum[0]+64*128)>>14),(int)((sum[1]+64*128)>>14),
                    (int)((sum[2]+64*128)>>14),origpal);
}

static void PlainRow (byte * dest, int count, byte colour)
{
   unsigned long c = colour;
   unsigned long * p;
   int i;

   if (count<=0)
      return;
   c |= c<<8;
   c |= c<<16;
   if ((long)dest&1)
      {
      *dest++ = (byte)c;
      count--;
      }
   if (((long)dest&2) && count>1)
      {
      *(unsigned short *)dest = (unsigned short)c;
      dest += 2;
      count -= 2;
      }
   p = (unsigned long *)dest;
   for (i=count>>5;i>0;i--)
      {
      *p++ = c; *p++ = c; *p++ = c; *p++ = c;
      *p++ = c; *p++ = c; *p++ = c; *p++ = c;
      }
   for (i=(count&31)>>2;i>0;i--)
      *p++ = c;
   dest = (byte *)p;
   if (count&2)
      {
      *(unsigned short *)dest = (unsigned short)c;
      dest += 2;
      }
   if (count&1)
      *dest = (byte)c;
}
#else
#define RowDiv(a,b) ((a)/(b))
#endif

void DrawHLine (int xleft, int xright, int yp)
{
   int plane;
   byte * buf;
   byte * dest;
   int startxfrac;
   int startyfrac;
   int height;
//   int length;
   int ofs;

   if (yp==centery)
      return;
   if (yp>centery)
      {
      int hd;

      buf=floor;
      hd=yp-centery;
      height=RowDiv(hd<<13,maxheight-pheight+32);
      }
   else
      {
      int hd;

      /* ROTT bug? It'd draw when there was no ceiling. - SBF */
      if (ceiling == NULL) return;
      
      buf=ceiling;
      
      hd=centery-yp;
      height=RowDiv(hd<<13,pheight);
      }
   SetFCLightLevel(height>>(8-HEIGHTFRACTION-1));
#if defined(ATARI_NATIVE)
   if (!fandc)
      {
      if (!plainknown)
         {
         plaincolour[0] = FlatAverage(floor);
         if (ceiling != NULL)
            plaincolour[1] = FlatAverage(ceiling);
         plainknown = true;
         }
#if ATARI_LOWDETAIL_FLATS
      if (doublestep>0) // whole pairs, as atari_row2's
         {
         xleft &= ~1;
         xright |= 1;
         }
#endif
      PlainRow((byte *)bufferofs+ylookup[yp]+xleft, xright-xleft+1,
               shadingtable[plaincolour[buf==ceiling]]);
      return;
      }
#endif
	mr_xstep = RowDiv(viewsin<<8,height);
	mr_ystep = RowDiv(viewcos<<8,height);

#if defined(ATARI_NATIVE)
	startxfrac = (viewx>>1) + (int)(RowMul(mr_ystep,scale)>>2) -
                (int)(RowMul(mr_xstep,centerx-xleft)>>2);
	startyfrac = (viewy>>1) - (int)(RowMul(mr_xstep,scale)>>2) -
                (int)(RowMul(mr_ystep,centerx-xleft)>>2);
#else
	startxfrac = ((viewx>>1) + FixedMulShift(mr_ystep,scale,2))-
                FixedMulShift(mr_xstep,(centerx-xleft),2);

	startyfrac = ((viewy>>1) - FixedMulShift(mr_xstep,scale,2))-
                FixedMulShift(mr_ystep,(centerx-xleft),2);
#endif

   dest=(byte *)bufferofs+ylookup[yp];

/* TODO: horizontal isn't as easy as vertical in packed */
#if defined(ATARI_NATIVE) && ATARI_LOWDETAIL_FLATS
   if (doublestep>0 && iGLOBAL_SCREENWIDTH == 320)
      {
      /* Low detail, as DOS ROTT draws floors and ceilings (the DOS branch
       * below): a texel for each pair of pixels, from the pair's left
       * one, written to both (atari_col.S). */
      if (xleft&1)
         xleft--;
      if (xright >= xleft)
         {
         const unsigned short * words = RowWords();
         unsigned long frac = (startyfrac<<16) + (startxfrac&0xffff);
         unsigned long step = ((mr_ystep>>1)<<16) + ((mr_xstep>>1)&0xffff);
         if (words)
            atari_row2w(((xright-xleft)>>1)+1, dest+xleft, buf, words, frac, step);
         else
            atari_row2(((xright-xleft)>>1)+1, dest+xleft, buf, shadingtable,
                       frac, step);
         }
      return;
      }
#endif
#ifdef DOS
   if (doublestep>0)
      {
      if (xleft&1)
         xleft--;

#ifdef DOS
      for (plane=xleft;plane<xleft+4;plane+=2)
#endif
         {

#ifdef DOS
         mr_dest=dest+(plane>>2);
#else
         mr_dest=dest+xleft;
#endif

         mr_xfrac = startxfrac;
		   mr_yfrac = startyfrac;

#ifdef DOS
         startxfrac+=mr_xstep>>1;
         startyfrac+=mr_ystep>>1;

         mr_count=((xright-plane)>>2)+1;
#else
         mr_count = xright - xleft;
#endif

         if (mr_count)
            {
#ifdef DOS
            int p;
            ofs=((plane&3)<<3)+(plane&3)+1;
//          VGAMAPMASK(*((byte *)mapmasks1+ofs));
            p=plane&3;
            VGAMAPMASK((1<<p) + (1<<(p+1)));
#endif
            DrawRow(mr_count,mr_dest,buf);

#if 0
            ofs=(byte)*((byte *)mapmasks2+ofs);
            if (ofs!=0)
               {
               VGAMAPMASK(ofs);
               DrawRow(mr_count,mr_dest+1,buf);
               }
#endif
            }
         }
      }
   else
#endif
      {
#ifdef DOS
      for (plane=xleft;plane<xleft+4;plane++)
#endif
         {
#ifdef DOS
         mr_dest=dest+(plane>>2);
         VGAWRITEMAP(plane&3);
#else
         mr_dest=dest+xleft;
#endif

         mr_xfrac = startxfrac;
         mr_yfrac = startyfrac;

#ifdef DOS
         startxfrac+=mr_xstep>>2;
         startyfrac+=mr_ystep>>2;

         mr_count=((xright-plane)>>2)+1;
#else
        // back off the pixel increment (orig. is 4x)
        mr_xstep >>= 2;
        mr_ystep >>= 2;
        
        mr_count = xright-xleft+1;
#endif

         if (mr_count)
            DrawRow(mr_count,mr_dest,buf);
         }
      }

}

void DrawPlanes( void )
{
   int x,y;
   int twall;
   int bwall;

   if (sky)
      DrawSky();
   else
      {
      y=0;
      for (x=0;x<viewwidth;x++)
         {
         twall=posts[x].ceilingclip;
         while (y<twall)
            {
            xstarts[y]=x;
            y++;
            }
         while (y>twall)
            {
            y--;
            DrawHLine(xstarts[y],x-1,y);
            }
         }
      while (y>0)
         {
         y--;
         DrawHLine(xstarts[y],viewwidth-1,y);
         }
      }
   y=viewheight-1;
   for (x=0;x<viewwidth;x++)
      {
      bwall=posts[x].floorclip;
      while (y>bwall)
         {
         xstarts[y]=x;
         y--;
         }
      while (y<bwall)
         {
         y++;
         DrawHLine(xstarts[y],x-1,y);
         }
      }
   while (y<viewheight-1)
      {
      y++;
      DrawHLine(xstarts[y],viewwidth-1,y);
      }
}

#ifndef DOS
void DrawRow(int count, byte * dest, byte * src)
{
	unsigned frac, fracstep;
	int coord;

#if defined(ATARI_NATIVE)
	{
		/* atari_col.S: the same pixels, two and a half times as fast */
		extern void atari_row(long count, byte *dest, const byte *flat,
		                      const byte *shade, unsigned long frac,
		                      unsigned long step);
		if (count > 0)
			atari_row(count, dest, src, shadingtable,
			          (mr_yfrac<<16) + (mr_xfrac&0xffff),
			          (mr_ystep<<16) + (mr_xstep&0xffff));
		return;
	}
#endif

	frac = (mr_yfrac<<16) + (mr_xfrac&0xffff);
	fracstep = (mr_ystep<<16) + (mr_xstep&0xffff);

	while (count--) {
		/* extract the x/y coordinates */
		coord = ((frac >> (32-7)) | ((frac >> (32-23)) << 7)) & 16383;
		
		*dest++ = shadingtable[src[coord]];
		frac += fracstep;
	}
}
#endif
