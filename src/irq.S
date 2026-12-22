/* SPDX-License-Identifier: GPL-3.0-or-later
 * WaveX DM-32: the interrupt entry. Saves r0-r13, r15, EPSR and EPC on the stack in use, ends the interrupt at the
 * PIC, calls the source's handler from irq_table (source = vector - 32, read from PSR bits 23:16), restores, rte. */
	.text
	.global	irq_entry
	.type	irq_entry, @function
	.balign	4
irq_entry:
	subi	sp, 68
	stm	r0-r13, (sp)
	stw	r15, (sp, 56)
	mfcr	r0, epsr
	stw	r0, (sp, 60)
	mfcr	r0, epc
	stw	r0, (sp, 64)

	lrw	r1, 0x17000010		/* PIC end of interrupt */
	movi	r2, 4
	stw	r2, (r1, 0)

	mfcr	r0, psr
	lsri	r0, r0, 16
	zextb	r0, r0
	subi	r0, 32
	movi	r1, 64
	cmphs	r0, r1
	bt	1f
	lrw	r1, irq_table
	lsli	r2, r0, 2
	addu	r1, r1, r2
	ldw	r1, (r1, 0)
	cmpnei	r1, 0
	bf	1f
	jsr	r1
1:
	ldw	r0, (sp, 64)
	mtcr	r0, epc
	ldw	r0, (sp, 60)
	mtcr	r0, epsr
	ldw	r15, (sp, 56)
	ldm	r0-r13, (sp)
	addi	sp, 68
	rte
	.size	irq_entry, . - irq_entry

/* A trap (any exception that is not an interrupt): onto a whole stack first, whatever happened to the one in use,
 * then the C handler in board.c, which never comes back. */
	.global	trap_entry
	.type	trap_entry, @function
	.balign	4
trap_entry:
	psrclr	ie
	lrw	r0, __stack_top
	mov	sp, r0
	jbsr	trap_c
2:	br	2b
