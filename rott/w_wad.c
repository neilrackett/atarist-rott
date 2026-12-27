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
// W_wad.c

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <alloca.h>

#if defined(ATARI_NATIVE)
#include <mint/osbind.h>
#include "atari_tables.h"
#endif

#if PLATFORM_DOS
#include <malloc.h>
#include <conio.h>
#include <io.h>
#endif

#include "rt_def.h"
#include "rt_util.h"
#include "_w_wad.h"
#include "w_wad.h"
#include "z_zone.h"
#include "isr.h"
#include "develop.h"

#if defined(ATARI_NATIVE)
static void wad_dbg(const char *msg) { Cconws(msg); }
#endif

#if defined(__MINT__)
#if defined(ATARI_NATIVE)
// toupper without the call for the letters (lump names are ASCII)
static __inline__ unsigned wad_upper(unsigned c)
{
    if (c >= 'a' && c <= 'z')
        return c - ('a' - 'A');
    return (c >= 0x80) ? (unsigned char)toupper(c) : c;
}
#else
#define wad_upper(c) toupper(c)
#endif

static int wad_name_eq(const char *lumpname, const char *name8)
{
    int i;
    for (i = 0; i < 8; ++i)
    {
        unsigned char a = (unsigned char)lumpname[i];
        unsigned char b = (unsigned char)name8[i];
        if (a == ' ' || a == '\0')
            a = 0;
        if (b == ' ' || b == '\0')
            b = 0;
        if (a == 0 || b == 0)
            return a == b;
        if (wad_upper(a) != wad_upper(b))
            return 0;
    }
    return 1;
}
#endif

#if defined(ATARI_NATIVE)
static void wad_dbg_num(const char *label, long v)
{
    char buf[64];
    sprintf(buf, "%s%ld\r\n", label, v);
    Cconws(buf);
}
#endif

#include "rt_crc.h"
#include "rt_main.h"
#include "atari_menubench.h"

//=============
// GLOBALS
//=============

int             numlumps;
void            **lumpcache;

//=============
// STATICS
//=============

static lumpinfo_t      *lumpinfo;              // location of each lump on disk

#if defined(ATARI_NATIVE)
//
// Lump names by hash, for W_CheckNumForName: its search upper-cased every
// character of every name, 3ms a lookup on a Mega STE, and setting up a
// level makes thousands. Built when first needed (again if a file was
// added since), under the search's own rules: the first lump of a name
// wins, a name ends at a space or a 0, and case is ignored. A name in
// that form already (upper case, 0 after its end: all of ROTT's) matches
// a key in two compares; any other is compared as the search did.
//
#define WAD_HASH_SIZE 1024
static unsigned short *wad_hash_head;   // WAD_HASH_SIZE, 0xFFFF: none
static unsigned short *wad_hash_next;   // one a lump
static byte *wad_hash_plain;            // a bit a lump: its name is a key
static int wad_hash_lumps = -1;         // numlumps it was built for

typedef union
{
   char c[8];
   unsigned long l[2];
} wad_key_t;

// name as compared (upper case to its end, at most 8, 0 after) into key;
// returns its hash
static unsigned wad_key(const char *name, wad_key_t *key)
{
   unsigned h = 0;
   int i;

   key->l[0] = key->l[1] = 0;
   for (i = 0; i < 8; i++)
      {
      unsigned c = (unsigned char)name[i];

      if (c == ' ' || c == 0)
         break;
      c = wad_upper(c); // as wad_name_eq compares them
      key->c[i] = (char)c;
      h = (h << 5) - h + c;
      }
   return (h ^ (h >> 10)) & (WAD_HASH_SIZE - 1);
}

static int wad_hash_build(void)
{
   int i;

   free(wad_hash_head);
   free(wad_hash_next);
   free(wad_hash_plain);
   wad_hash_head = NULL;
   wad_hash_next = NULL;
   wad_hash_plain = NULL;
   wad_hash_lumps = -1;
   if (numlumps <= 0 || numlumps >= 0xFFFF)
      return 0;
   wad_hash_head = malloc(WAD_HASH_SIZE * sizeof(*wad_hash_head));
   wad_hash_next = malloc(numlumps * sizeof(*wad_hash_next));
   wad_hash_plain = calloc((numlumps + 7) >> 3, 1);
   if (wad_hash_head == NULL || wad_hash_next == NULL || wad_hash_plain == NULL)
      return 0; // the plain search, then
   memset(wad_hash_head, 0xFF, WAD_HASH_SIZE * sizeof(*wad_hash_head));
   // from the last, so each chain runs first lump to last
   for (i = numlumps - 1; i >= 0; i--)
      {
      wad_key_t key;
      const unsigned h = wad_key(lumpinfo[i].name, &key);

      wad_hash_next[i] = wad_hash_head[h];
      wad_hash_head[h] = (unsigned short)i;
      if (!memcmp(lumpinfo[i].name, key.c, 8))
         wad_hash_plain[i >> 3] |= (byte)(1 << (i & 7));
      }
   wad_hash_lumps = numlumps;
   return 1;
}
#endif


#if (DATACORRUPTIONTEST == 1)
static byte *lumpcheck;
#endif

/*
============================================================================

                                                LUMP BASED ROUTINES

============================================================================
*/

/*
====================
=
= W_AddFile
=
= All files are optional, but at least one file must be found
= Files with a .wad extension are wadlink files with multiple lumps
= Other files are single lumps with the base filename for the lump name
=
====================
*/

void W_AddFile (char *_filename)
{
#if defined(ATARI_NATIVE)
    wad_dbg("W_AddFile: ");
    wad_dbg(_filename);
    wad_dbg("\r\n");
#endif
        wadinfo_t               header;
        lumpinfo_t              *lump_p;
        unsigned                i;
        int                     handle, length;
        int                     startlump;
        filelump_t              *fileinfo, *fileinfo_base, singleinfo;

        char filename[MAX_PATH];
        char buf[MAX_PATH+100];//bna++

        strncpy(filename, _filename, sizeof (filename));
        filename[sizeof (filename) - 1] = '\0';
        FixFilePath(filename);

		//bna section start
#if !defined(ATARI_NATIVE)
		if (access (filename, 0) != 0) {
			strcpy (buf,"Error, Could not find User file '");
			strcat (buf,filename);
			strcat (buf,"', ignoring file");
			printf("%s", buf);
		}
#endif
		//bna section end

//
// read the entire file in
//      FIXME: shared opens

#if defined(ATARI_NATIVE)
    wad_dbg("W_AddFile: open\r\n");
#endif
#ifdef PLATFORM_DOS
        if ( (handle = open (filename,O_RDWR | O_BINARY)) == -1)
#else
        if ( (handle = open (filename,O_RDONLY | O_BINARY)) == -1)
#endif
        {
#if defined(ATARI_NATIVE)
            char cwd[64];
            if (getcwd(cwd, sizeof(cwd)) == NULL)
                strcpy(cwd, "?");
            wad_dbg("W_AddFile: open failed ");
            wad_dbg(filename);
            wad_dbg(" cwd=");
            wad_dbg(cwd);
            wad_dbg("\r\n");
#endif
            return;
        }
#if defined(ATARI_NATIVE)
        wad_dbg("W_AddFile: open ok\r\n");
#endif

        startlump = numlumps;

        if ( (strcmpi (filename+strlen(filename)-3 , "wad" ) ) &&
             (strcmpi (filename+strlen(filename)-3 , "rts" ) ) )
        {
        // single lump file
                if (!quiet)
                   printf("    Adding single file %s.\n",filename);
                fileinfo = &singleinfo;
                fileinfo_base = &singleinfo;
                singleinfo.filepos = 0;
                singleinfo.size = LONG(filelength(handle));
                ExtractFileBase (filename, singleinfo.name);
                numlumps++;
        }
        else
        {
        // WAD file
                if (!quiet)
                   printf("    Adding %s.\n",filename);
                read (handle, &header, sizeof(header));
#if defined(ATARI_NATIVE)
                wad_dbg("W_AddFile: header ok\r\n");
#endif
                if (strncmp(header.identification,"IWAD",4))
                        Error ("Wad file %s doesn't have IWAD id\n",filename);
                header.numlumps = IntelLong(LONG(header.numlumps));
                header.infotableofs = IntelLong(LONG(header.infotableofs));
#if defined(__MINT__)
                if (header.numlumps < 0 || header.numlumps > 20000)
                        Error ("Wad file %s has invalid lump count %d\n", filename, header.numlumps);
#endif
                length = header.numlumps*sizeof(filelump_t);
#if defined(__MINT__)
                fileinfo = (filelump_t *)SafeMalloc(length);
                if (!fileinfo)
                   Error ("Wad file could not allocate header info");
#else
                fileinfo = alloca (length);
                if (!fileinfo)
                   Error ("Wad file could not allocate header info on stack");
#endif
                fileinfo_base = fileinfo;
                lseek (handle, header.infotableofs, SEEK_SET);
                read (handle, fileinfo, length);
                
                numlumps += header.numlumps;
        }

//
// Fill in lumpinfo
//
        Z_Realloc((void **)&lumpinfo,numlumps*sizeof(lumpinfo_t));
//        lumpinfo = realloc (lumpinfo, numlumps*sizeof(lumpinfo_t));
//        if (!lumpinfo)
//           Error("W_AddFile: Could not realloc %ld bytes",numlumps*sizeof(lumpinfo_t));
        lump_p = &lumpinfo[startlump];

        for (i=startlump ; i<(unsigned int)numlumps ; i++,lump_p++, fileinfo++)
        {
                fileinfo->filepos = IntelLong(LONG(fileinfo->filepos));
                fileinfo->size = IntelLong(LONG(fileinfo->size));
                lump_p->handle = handle;
                lump_p->position = LONG(fileinfo->filepos);
                lump_p->size = LONG(fileinfo->size);
                strncpy (lump_p->name, fileinfo->name, 8);
        }
#if defined(__MINT__)
        if (fileinfo_base && fileinfo_base != &singleinfo)
        {
                SafeFree((void *)fileinfo_base);
        }
#endif
}



/*
====================
=
= W_CheckWADIntegrity
=
====================
*/

void W_CheckWADIntegrity ( void )
{
   int crc;

// CRC disabled because it's not very useful these days

#ifdef DOS
   crc = CalculateCRC ((byte *)lumpinfo, numlumps*sizeof(lumpinfo_t) );

   if (crc != WADCHECKSUM)
      {
      printf("==============================================================================\n");
      printf("ATTENTION: This version of ROTT has been modified.  If you would like to get\n");
      printf("a copy of the original game, call 1-800-APOGEE1 or run ROTTHELP.EXE.\n");
      printf("      You will not receive technical support for this modified version.\n");
//      printf("                        Press any key to continue\n");
      printf("==============================================================================\n");
//      printf("crc=%ld\n",crc);
//      getch();
      }
#endif
}



/*
====================
=
= W_InitMultipleFiles
=
= Pass a null terminated list of files to use.
=
= All files are optional, but at least one file must be found
=
= Files with a .wad extension are idlink files with multiple lumps
=
= Other files are single lumps with the base filename for the lump name
=
= Lump names can appear multiple times. The name searcher looks backwards,
= so a later file can override an earlier one.
=
====================
*/

void W_InitMultipleFiles (char **filenames)
{
#if defined(ATARI_NATIVE)
    wad_dbg("W_InitMultipleFiles\r\n");
#endif
#if defined(ATARI_NATIVE)
    wad_dbg("W_InitMultipleFiles: begin\r\n");
#endif
//
// open all the files, load headers, and count lumps
//
        numlumps = 0;
        lumpinfo = SafeMalloc(5);   // will be realloced as lumps are added

        for ( ; *filenames ; filenames++)
        {
#if defined(ATARI_NATIVE)
            wad_dbg("W_InitMultipleFiles: file ");
            wad_dbg(*filenames);
            wad_dbg("\r\n");
#endif
            W_AddFile (*filenames);
        }

        if (!numlumps)
        {
#if defined(ATARI_NATIVE)
            wad_dbg("W_InitFiles: no files found\r\n");
#endif
            Error ("W_InitFiles: no files found");
        }

//
// set up caching
//
        lumpcache = calloc (numlumps, sizeof(*lumpcache));
        if (!lumpcache)
           Error("W_InitFiles: lumpcache malloc failed size=%d\n",numlumps<<2);

        if (!quiet)
           printf("W_Wad: Wad Manager Started NUMLUMPS=%ld\n",(long int)numlumps);
#if (DATACORRUPTIONTEST == 1)
        lumpcheck=SafeMalloc(numlumps);
        memset(lumpcheck,255,numlumps);
#endif
#ifdef DOS
        if (!SOUNDSETUP)
#endif
           W_CheckWADIntegrity ();
#if defined(ATARI_NATIVE)
    wad_dbg("W_InitMultipleFiles: done\r\n");
#endif
}




/*
====================
=
= W_InitFile
=
= Just initialize from a single file
=
====================
*/

void W_InitFile (char *filename)
{
        char    *names[2];

        names[0] = filename;
        names[1] = NULL;
        W_InitMultipleFiles (names);
}



/*
====================
=
= W_NumLumps
=
====================
*/

int     W_NumLumps (void)
{
        return numlumps;
}



/*
====================
=
= W_CheckNumForName
=
= Returns -1 if name not found
=
====================
*/

#if defined(ATARI_NATIVE)
static int W_FindNumForName (char *name);

//
// The answers to the last few names asked, by the name's address: a level's
// set-up asks for the same ones ("WALLSTRT") thousands of times, and folding
// and hashing a name is most of a lookup.
//
int     W_CheckNumForName (char *name)
{
        static struct { char text[8]; int lump; int lumps; } last[32];
        const int slot = (int)(((unsigned long)name >> 1) & 31);
        char *text = last[slot].text;
        int i;

        if (last[slot].lumps == numlumps && numlumps > 0)
        {
                for (i = 0; i < 8 && name[i] == text[i]; i++)
                        if (!name[i])
                                return last[slot].lump;
                if (i == 8)
                        return last[slot].lump;
        }
        for (i = 0; i < 8 && name[i]; i++)
                text[i] = name[i];
        for (; i < 8; i++)
                text[i] = 0;
        last[slot].lump = W_FindNumForName (name);
        last[slot].lumps = numlumps;
        return last[slot].lump;
}

static int W_FindNumForName (char *name)
#else
int     W_CheckNumForName (char *name)
#endif
{
        char    name8[9];
        lumpinfo_t      *lump_p;
        lumpinfo_t      *endlump;

#if defined(ATARI_NATIVE)
        if ((name[0] == 't' || name[0] == 'T') &&
            (!strcmp(name, "tables") || !strcmp(name, "TABLES")))
        {
                char buf[64];
                sprintf(buf, "W_CheckNumForName: %s numlumps=%d\r\n", name, numlumps);
                Cconws(buf);
        }
#endif

// make the name into two integers for easy compares

#if defined(ATARI_NATIVE)
        {
           // strncpy and strupr in one, without their calls
           int i;

           for (i = 0; i < 8 && name[i]; i++)
              name8[i] = (char)wad_upper((unsigned char)name[i]);
           for (; i < 9; i++)
              name8[i] = 0;
        }
#else
        strncpy (name8,name,8);
        name8[8] = 0;                   // in case the name was a fill 8 chars
        strupr (name8);                 // case insensitive
#endif


#if defined(ATARI_NATIVE)
        if (wad_hash_lumps == numlumps || wad_hash_build())
           {
           wad_key_t key;
           unsigned short i = wad_hash_head[wad_key(name8, &key)];

           while (i != 0xFFFF)
              {
              const unsigned long *n = (const unsigned long *)lumpinfo[i].name;

              if ((wad_hash_plain[i >> 3] & (1 << (i & 7))) ?
                     (n[0] == key.l[0] && n[1] == key.l[1]) :
                     wad_name_eq(lumpinfo[i].name, name8))
                 return i;
              i = wad_hash_next[i];
              }
           lump_p = endlump = lumpinfo; // not there
           }
        else
           {
           lump_p = lumpinfo;
           endlump = lumpinfo + numlumps;
           }
#else
// scan backwards so patch lump files take precedence

        lump_p = lumpinfo;
        endlump = lumpinfo + numlumps;
#endif

        while (lump_p != endlump)
           {
#if defined(__MINT__)
           if (wad_name_eq(lump_p->name, name8))
              return lump_p - lumpinfo;
#else
           if (!memcmp(lump_p->name, name8, 8))
              return lump_p - lumpinfo;
#endif
           lump_p++;
           }

#if defined(ATARI_NATIVE)
        if (!strcmp(name8, "TABLES"))
        {
                int k;
                char dump[16];
                Cconws("W_CheckNumForName: TABLES not found, first 10 lumps:\r\n");
                for (k = 0; k < numlumps && k < 10; ++k)
                {
                        memcpy(dump, lumpinfo[k].name, 8);
                        dump[8] = 0;
                        Cconws(dump);
                        Cconws("\r\n");
                }
        }
#endif


        return -1;
}


/*
====================
=
= W_GetNumForName
=
= Calls W_CheckNumForName, but bombs out if not found
=
====================
*/

int     W_GetNumForName (char *name)
{
        int     i;

        i = W_CheckNumForName (name);
        if (i != -1)
                return i;

#if defined(__MINT__)
        if (!strcmpi(name, "mmbk"))
        {
                int fb = W_CheckNumForName("backtile");
                if (fb == -1)
                        fb = W_CheckNumForName("eraseb");
                if (fb == -1)
                        fb = W_CheckNumForName("erase");
                if (fb != -1)
                        return fb;
        }
#endif
#if defined(ATARI_NATIVE)
        {
                char buf[80];
                sprintf(buf, "W_GetNumForName missing: %s\r\n", name);
                Cconws(buf);
        }
#endif
        Error ("W_GetNumForName: %s not found!",name);
        return -1;
}


/*
====================
=
= W_LumpLength
=
= Returns the buffer size needed to load the given lump
=
====================
*/

int W_LumpLength (int lump)
{
        if (lump >= numlumps)
                Error ("W_LumpLength: %i >= numlumps",lump);
        return lumpinfo[lump].size;
}

/*
====================
=
= W_GetNameForNum
=
====================
*/

char *  W_GetNameForNum (int i)
{

        if (i>=numlumps)
           Error ("W_GetNameForNum: %i >= numlumps",i);
        return &(lumpinfo[i].name[0]);
}

/*
====================
=
= W_ReadLump
=
= Loads the lump into the given buffer, which must be >= W_LumpLength()
=
====================
*/
int readinglump;
byte * lumpdest;
void W_ReadLump (int lump, void *dest)
{
        int                     c;
        lumpinfo_t      *l;

        readinglump=lump;
        lumpdest=dest;
        if (lump >= numlumps)
                Error ("W_ReadLump: %i >= numlumps",lump);
        if (lump < 0)
                Error ("W_ReadLump: %i < 0",lump);
        l = lumpinfo+lump;

        ATARI_MENU_NOTE('L', l->size);
        lseek (l->handle, l->position, SEEK_SET);
        c = read (l->handle, dest, l->size);
        if (c < l->size)
                Error ("W_ReadLump: only read %i of %i on lump %i",c,l->size,lump);
}


/*
====================
=
= W_WriteLump
=
= Writes the lump into the given buffer, which must be >= W_LumpLength()
=
====================
*/

void W_WriteLump (int lump, void *src)
{
   int        c;
   lumpinfo_t *l;

   if (lump >= numlumps)
      Error ("W_WriteLump: %i >= numlumps",lump);
   if (lump < 0)
      Error ("W_WriteLump: %i < 0",lump);
   l = lumpinfo+lump;

   lseek (l->handle, l->position, SEEK_SET);
   c = write (l->handle, src, l->size);
   if (c < l->size)
      Error ("W_WriteLump: only wrote %i of %i on lump %i",c,l->size,lump);
}


/*
====================
=
= W_CacheLumpNum
=
====================
*/
void    *W_CacheLumpNum (int lump, int tag, converter_t converter, int numrec)
{
        if (lump >= (int)numlumps)
                Error ("W_CacheLumpNum: %i >= numlumps",lump);

        else if (lump < 0)
                Error ("W_CacheLumpNum: %i < 0  Taglevel: %i",lump,tag);

        if (!lumpcache[lump])
        {
                // read the lump in
#if (PRECACHETEST == 1)
                char str[9];
                strncpy(&str[0],W_GetNameForNum(lump),8);
                str[8]=0;
                SoftError("Lump #%d, %s cached at %ld tics size=%ld tag=%ld\n",lump,str,ticcount,W_LumpLength (lump),tag);
                if (W_LumpLength(lump)==0)
                   SoftError("Caching in zero length lump #%d, %s cached at %ld tics size=%ld tag=%ld\n",lump,str,ticcount,W_LumpLength (lump),tag);
#endif

#if (DATACORRUPTIONTEST == 1)
                {
                int length;

                *(lumpcheck+lump)=CHECKPERIOD;
                length=W_LumpLength(lump);
                Z_Malloc (length+sizeof(word), tag, &lumpcache[lump]);
                W_ReadLump (lump, lumpcache[lump]);
                Debug("Invoking endian converter on %p, %i records.\n", lumpcache[lump], numrec);
                converter(lumpcache[lump], numrec);

                *( (word *) ((byte *)lumpcache[lump]+length) ) = CalculateCRC (lumpcache[lump], length);
                }
#else
                Z_Malloc (W_LumpLength (lump), tag, &lumpcache[lump]);
                W_ReadLump (lump, lumpcache[lump]);
                Debug("Invoking endian converter on %p, %i records\n", lumpcache[lump], numrec);
                converter(lumpcache[lump], numrec);
#endif
        }
        else
           {
#if (DATACORRUPTIONTEST == 1)

               if (*(lumpcheck+lump)==255)
                  Error("Tried using lump%ld before reading it in\n",lump);
               (*(lumpcheck+lump))--;
               if (*(lumpcheck+lump)==0)
                  {
                  word storedcrc;
                  word crc;
                  int length;

                  *(lumpcheck+lump)=CHECKPERIOD;

                  length=W_LumpLength(lump);
                  storedcrc = *( (word *) ((byte *)lumpcache[lump]+length) );
                  crc = CalculateCRC (lumpcache[lump], length);
                  if (crc!=storedcrc)
                     Error("Data corruption lump=%ld\n",lump);
                  }
#endif
               Z_ChangeTag (lumpcache[lump],tag);
           }

        return lumpcache[lump];
}


/*
====================
=
= W_CacheLumpName
=
====================
*/

void    *W_CacheLumpName (char *name, int tag, converter_t converter, int numrec)
{
#if defined(ATARI_NATIVE)
        if (!strcmpi(name, "tables"))
        {
                static unsigned char *tables_blob = NULL;
                if (!tables_blob)
                {
                        int i;
                        int len = 0;
                        len += 4 + ((ATARI_PANGLE_LEN + 1) * 4);
                        len += 4 + (ATARI_SINTABLE_LEN * 4);
                        len += 4 + (ATARI_TANTABLE_LEN * 2);
                        len += 4 + (ATARI_GAMMATABLE_LEN);
                        tables_blob = (unsigned char *)SafeMalloc(len);
                        if (tables_blob)
                        {
                                unsigned char *p = tables_blob;
                                int v;
                                // write pangle
                                v = ATARI_PANGLE_LEN;
                                p[0] = (unsigned char)(v & 0xff);
                                p[1] = (unsigned char)((v >> 8) & 0xff);
                                p[2] = (unsigned char)((v >> 16) & 0xff);
                                p[3] = (unsigned char)((v >> 24) & 0xff);
                                p += 4;
                                for (i = 0; i < ATARI_PANGLE_LEN; ++i)
                                {
                                        v = atari_pangle[i];
                                        p[0] = (unsigned char)(v & 0xff);
                                        p[1] = (unsigned char)((v >> 8) & 0xff);
                                        p[2] = (unsigned char)((v >> 16) & 0xff);
                                        p[3] = (unsigned char)((v >> 24) & 0xff);
                                        p += 4;
                                }
                                // BuildTables expects length+1 ints for the first table.
                                v = atari_pangle[ATARI_PANGLE_LEN - 1];
                                p[0] = (unsigned char)(v & 0xff);
                                p[1] = (unsigned char)((v >> 8) & 0xff);
                                p[2] = (unsigned char)((v >> 16) & 0xff);
                                p[3] = (unsigned char)((v >> 24) & 0xff);
                                p += 4;
                                // write sintable
                                v = ATARI_SINTABLE_LEN;
                                p[0] = (unsigned char)(v & 0xff);
                                p[1] = (unsigned char)((v >> 8) & 0xff);
                                p[2] = (unsigned char)((v >> 16) & 0xff);
                                p[3] = (unsigned char)((v >> 24) & 0xff);
                                p += 4;
                                for (i = 0; i < ATARI_SINTABLE_LEN; ++i)
                                {
                                        v = atari_sintable[i];
                                        p[0] = (unsigned char)(v & 0xff);
                                        p[1] = (unsigned char)((v >> 8) & 0xff);
                                        p[2] = (unsigned char)((v >> 16) & 0xff);
                                        p[3] = (unsigned char)((v >> 24) & 0xff);
                                        p += 4;
                                }
                                // write tantable
                                v = ATARI_TANTABLE_LEN;
                                p[0] = (unsigned char)(v & 0xff);
                                p[1] = (unsigned char)((v >> 8) & 0xff);
                                p[2] = (unsigned char)((v >> 16) & 0xff);
                                p[3] = (unsigned char)((v >> 24) & 0xff);
                                p += 4;
                                for (i = 0; i < ATARI_TANTABLE_LEN; ++i)
                                {
                                        short s = atari_tantable[i];
                                        p[0] = (unsigned char)(s & 0xff);
                                        p[1] = (unsigned char)((s >> 8) & 0xff);
                                        p += 2;
                                }
                                // write gammatable
                                v = ATARI_GAMMATABLE_LEN;
                                p[0] = (unsigned char)(v & 0xff);
                                p[1] = (unsigned char)((v >> 8) & 0xff);
                                p[2] = (unsigned char)((v >> 16) & 0xff);
                                p[3] = (unsigned char)((v >> 24) & 0xff);
                                p += 4;
                                for (i = 0; i < ATARI_GAMMATABLE_LEN; ++i)
                                        *p++ = atari_gammatable[i];
                        }
                }
                if (tables_blob)
                        return tables_blob;
        }
#endif
        return W_CacheLumpNum (W_GetNumForName(name), tag, converter, numrec);
}
