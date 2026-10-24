/*
 * Copyright (C) 2026 SylveonDeko
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

.section .text._start, "ax"
.global _start
_start:
	msr daifset, #0xF
	msr cptr_el3, xzr
	ldr x0, =_vectors
	msr vbar_el3, x0
	isb
	ldr x0, =__stack_top
	mov sp, x0
	ldr x0, =__bss_start
	ldr x1, =__bss_end
1:	cmp x0, x1
	b.hs 2f
	str xzr, [x0], #8
	b 1b
2:	bl arch_init
	bl ipl_main
3:	wfi
	b 3b

.global pivot_stack
pivot_stack:
	mov sp, x0
	ret

.macro vector_entry id
	.balign 0x80
	mov x0, #\id
	b _excp_entry
.endm

.section .text.vectors, "ax"
.balign 0x800
_vectors:
	vector_entry 0
	vector_entry 1
	vector_entry 2
	vector_entry 3
	vector_entry 4
	vector_entry 5
	vector_entry 6
	vector_entry 7
	vector_entry 8
	vector_entry 9
	vector_entry 10
	vector_entry 11
	vector_entry 12
	vector_entry 13
	vector_entry 14
	vector_entry 15

_excp_entry:
	mrs x1, esr_el3
	mrs x2, elr_el3
	mrs x3, far_el3
	mov x4, sp
	bl arch_exception
1:	wfi
	b 1b
