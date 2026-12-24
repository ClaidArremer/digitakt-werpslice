| SPDX-License-Identifier: GPL-3.0-or-later
| WERPSLICE: the two stock routines it wraps. Each site jumps here (ws_update_s, ws_seg_s); the
| trampolines replay the two instructions a site covered and go on into the stock routine.
        .section .text
        .globl ws_stock_update
ws_stock_update:                        | 0x400ece8e: WERP's position, once a block
        lea     -60(%sp), %sp
        move.l  72(%sp), %d0
        jmp     0x400ece96

        .globl ws_stock_seg
ws_stock_seg:                           | 0x40074ebe: a WERP segment's start and end frames
        lea     -20(%sp), %sp
        movem.l %d2-%d6, (%sp)
        jmp     0x40074ec6
