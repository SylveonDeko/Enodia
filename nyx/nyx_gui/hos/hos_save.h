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

// System settings save, holds the Bluetooth pairing database.
#define HOS_SAVE_SYSTEM_SETTINGS 0x8000000000000050ull

void *hos_system_save_read(u64 save_id, u32 emu_sector, u32 *size);

#endif
