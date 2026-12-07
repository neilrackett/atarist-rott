/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * File: uptest_s.S
 * Description: UPTEST's copy for TT low (320x480, eight planes): a view
 *              half the screen's height or less, each row of it on two or
 *              four of the screen's lines, as TTQUAKE shows its 3D view
 *              (four, or two with every other line black). Each 32 bytes
 *              read from the cartridge are written to every line from the
 *              registers, not read again.
 *
 * void uptest_copy_tt(const void *src, void *dst, int rows, int bpr,
 *                     int lines);
 *
 * bpr: bytes in a row, a multiple of 32. lines: 4 (lines 0 to 3 of each
 * four) or 2 (lines 0 and 2). A row of the view takes 1280 bytes of the
 * screen either way.
 */

    .text
    .even

    .globl _uptest_copy_tt
_uptest_copy_tt:
    movem.l d2-d7/a2-a6,-(sp)
    move.l  48(sp),a0               | src (ROM4)
    move.l  52(sp),a1               | dst (screen)
    move.l  56(sp),d7               | rows
    ble.s   .Ldone
    move.l  60(sp),d6               | bytes in a row
    move.l  #1280,a5
    sub.l   d6,a5                   | from a row's end to the next row
    lsr.l   #5,d6                   | groups of 32
    subq.l  #1,d6
    bmi.s   .Ldone
    move.l  d6,a6                   | the count for dbf, each row
    cmp.l   #2,64(sp)
    beq.s   .Ltwo_row

.Lfour_row:
    move.l  a6,d6
.Lfour:
    movem.l (a0)+,d0-d5/a3-a4
    movem.l d0-d5/a3-a4,(a1)
    movem.l d0-d5/a3-a4,320(a1)
    movem.l d0-d5/a3-a4,640(a1)
    movem.l d0-d5/a3-a4,960(a1)
    lea     32(a1),a1
    dbf     d6,.Lfour
    add.l   a5,a1
    subq.l  #1,d7
    bne.s   .Lfour_row
    bra.s   .Ldone

.Ltwo_row:
    move.l  a6,d6
.Ltwo:
    movem.l (a0)+,d0-d5/a3-a4
    movem.l d0-d5/a3-a4,(a1)
    movem.l d0-d5/a3-a4,640(a1)
    lea     32(a1),a1
    dbf     d6,.Ltwo
    add.l   a5,a1
    subq.l  #1,d7
    bne.s   .Ltwo_row

.Ldone:
    movem.l (sp)+,d2-d7/a2-a6
    rts
