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

#ifndef _NYX64_H_
#define _NYX64_H_

#include <utils/types.h>
#include <memory_map.h>

#define NYX64_MAGIC      0x4134594E // "NY4A".
#define NYX64_MBOX_MAGIC 0x58424D4E // "NMBX".

typedef enum _nyx64_cmd_t
{
	NYX64_CMD_NONE = 0,
	NYX64_CMD_JUMP,
	NYX64_CMD_MINERVA_FREQ,
	NYX64_CMD_EXCEPTION
} nyx64_cmd_t;

typedef struct _nyx64_mbox_t
{
	u32 magic;
	u32 cmd;
	u32 arg;
	u32 seq;
	u32 ack;
	u32 parked;
	char sym[48];
} nyx64_mbox_t;

#define nyx64_mbox ((volatile nyx64_mbox_t *)NYX64_MBOX_ADDR)

void nyx64_jump(u32 entry);

#endif
