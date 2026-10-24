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

#ifndef _ARCH64_H_
#define _ARCH64_H_

#include <utils/types.h>

void arch_init();
void arch_cpu_boost(bool fast);
void arch_idle_init();
u32  arch_timer_ms();
bool arch_idle_us(u32 us);
void arch_cache_clean(const void *addr, u64 len);
void arch_cache_invalidate(const void *addr, u64 len);

#endif
