/* SPDX-License-Identifier: GPL-3.0-or-later
 * WaveX DM-32 entry. The Baofeng loader jumps to the first byte of the application at 0x0300C000. */
	.section .text.start, "ax"
	.global _start
_start:
	lrw	r0, 0x80000100		/* supervisor, exceptions on, interrupts off */
	mtcr	r0, psr
	lrw	r0, __stack_top
	mov	sp, r0
	jbsr	reset_c
1:	br	1b
