; The STMD cookie, for the launch API (rott/sidecart.c)
; Copyright (C) 2026 Neil Rackett
; SPDX-License-Identifier: GPL-3.0-or-later
;
; From Booster's boot_gem (term/atarist/src/main.s in rp2-booster-bootloader),
; which installs the same cookie: Booster isn't involved when the
; Multi-device powers on with this firmware. Its value, the launch block's
; address, is the same in every firmware, so it outlives a change of them.
;
; install_cookie: in supervisor mode, at boot, before any program runs (the
; memory it takes is never freed). Position independent. Uses d0-d1/d3-d4
; and a0-a2/a4.

COOKIE_STMD		equ $53544D44		; 'STMD'
COOKIE_JAR_SPARE	equ 8			; free slots in a new jar
LAUNCH_BLOCK_ADDR	equ (ROM4_ADDR + $F240)	; MD_LAUNCH_OFFSET
_p_cookies		equ $5a0
resvalid		equ $426		; RESMAGIC if resvector is used
resvector		equ $42a
RESMAGIC		equ $31415926

install_cookie:
	moveq #1,d3			; slots in use, with the end marker
	move.l _p_cookies.w,d4		; the old jar, or 0
	beq.s .new_jar			; no jar before TOS 1.06
	move.l d4,a0
.next:
	move.l (a0),d0
	beq.s .end			; the end marker
	cmp.l #COOKIE_STMD,d0
	beq.s .done			; there already
	addq.l #8,a0
	addq.l #1,d3
	bra.s .next
.end:
	cmp.l 4(a0),d3			; it holds the number of slots
	bcc.s .new_jar			; none free after it
.add:
	clr.l 8(a0)			; the new end marker first, so that the
	move.l 4(a0),12(a0)		; jar always has one
	move.l #COOKIE_STMD,(a0)+
	move.l #LAUNCH_BLOCK_ADDR,(a0)
.done:
	rts

.new_jar:
	move.l d3,d0			; the reset handler, then the jar
	addq.l #COOKIE_JAR_SPARE,d0
	lsl.l #3,d0
	add.w #cookie_reset_end-cookie_reset,d0
	move.l d0,-(sp)
	move.w #72,-(sp)		; GEMDOS Malloc
	trap #1
	addq.l #6,sp
	tst.l d0
	ble.s .done			; no memory: no cookie
	move.l d0,a4
	move.l d0,a0
	lea cookie_reset(pc),a1
	moveq #((cookie_reset_end-cookie_reset)/2)-1,d0
.copy_reset:
	move.w (a1)+,(a0)+
	dbf d0,.copy_reset
	move.l a0,a2			; the new jar
	move.l d4,a1
	move.l d3,d0
	bra.s .copy_next
.copy:
	move.l (a1)+,(a0)+
	move.l (a1)+,(a0)+
.copy_next:
	subq.l #1,d0
	bne.s .copy
	clr.l (a0)			; its end marker
	addq.l #COOKIE_JAR_SPARE,d3
	move.l d3,4(a0)
	tst.l d4
	bne.s .set_jar			; TOS puts its own jar back on reset
; A TOS without a jar keeps the pointer through a reset, but not the memory it
; points to, so clear it then.
	move.l resvalid.w,cookie_reset_valid-cookie_reset(a4)
	move.l resvector.w,cookie_reset_vector-cookie_reset(a4)
	move.l a4,resvector.w
	move.l #RESMAGIC,resvalid.w
.set_jar:
	move.l a2,_p_cookies.w
	bra.s .add

; Copied in front of the new jar. TOS calls it on reset with the return
; address in a6, then looks at resvalid again, which runs the handler from
; before this one.
cookie_reset:
	clr.l _p_cookies.w
	move.l cookie_reset_valid(pc),resvalid.w
	move.l cookie_reset_vector(pc),resvector.w
	jmp (a6)
cookie_reset_valid:
	dc.l 0
cookie_reset_vector:
	dc.l 0
cookie_reset_end:
