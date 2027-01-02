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

#ifndef _GUI_ENTRIES_H_
#define _GUI_ENTRIES_H_

#include <libs/lvgl/lvgl.h>
#include <utils/ini.h>
#include <utils/types.h>

// One boot entry with its launch index in hekate_ipl.ini or bootloader/ini
typedef struct _nyx_entry_t
{
	ini_sec_t *sec;
	u32  idx;
	bool more;
	bool shown;
} nyx_entry_t;

typedef struct _nyx_entries_t
{
	link_t main;
	link_t more;
	nyx_entry_t *ents;
	u32 count;
} nyx_entries_t;

// Boot entries in the order saved from the Boot Entries window, hidden ones included. SD must be mounted.
u32  nyx_entries_load(nyx_entries_t *e, bool main_cfg, bool more_cfg);
void nyx_entries_free(nyx_entries_t *e);

lv_result_t create_window_boot_entries(lv_obj_t *btn);

#endif
