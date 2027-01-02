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

#ifndef _HOS_SAVE_H_
#define _HOS_SAVE_H_

#include <utils/types.h>

// System settings save, holds the Bluetooth pairing database
#define HOS_SAVE_SYSTEM_SETTINGS 0x8000000000000050ull

void *hos_system_save_read(u64 save_id, u32 emu_sector, const char *emu_path, u32 *size);

/// What the Boot Check found on the sysMMC or an emuMMC.
typedef struct _hos_boot_check_t
{
	char pkg1_date[15];
	bool pkg1_read;
	bool gpt;
	bool gpt_backup;
	bool parts;
	bool system;
	u32  sectors;
	u32  have;
	u32  fw;
	char fw_str[24];
} hos_boot_check_t;

/// Reads the BOOT0 package1 date and checks the GPT and SYSTEM of the sysMMC, or of the emuMMC at emu_sector or in emu_path.
int hos_boot_check(u32 emu_sector, const char *emu_path, hos_boot_check_t *c);

#endif
