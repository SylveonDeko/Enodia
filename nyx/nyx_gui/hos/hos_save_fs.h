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

#ifndef _HOS_SAVE_FS_H_
#define _HOS_SAVE_FS_H_

#include <utils/types.h>

// Read only access to the files of a HOS save container held in memory. Hashes and the CMAC are not verified.
typedef struct _save_fs_t
{
	const u8 *img;
	u32 img_size;
	const u8 *hdr;

	const u8 *data_remap;
	u32 data_remap_count;
	const u8 *meta_remap;
	u32 meta_remap_count;

	u8 *duplex_data;
	u32 duplex_data_size;

	u32 *journal_map;
	u32 journal_blocks;
	u32 journal_block_size;
	u64 journal_data_offset;
	u64 data_level_offset;

	u8 *fat;
	u32 fat_size;
	u32 block_size;
} save_fs_t;

typedef void (*save_fs_sha256_t)(void *hash, const void *data, u32 size);

int  save_fs_open(save_fs_t *fs, const u8 *img, u32 img_size, save_fs_sha256_t sha256);
// Reads a file from the save root, the first file when name is NULL. The caller frees the buffer.
int  save_fs_read_file(save_fs_t *fs, const char *name, u8 **data, u32 *size);
void save_fs_close(save_fs_t *fs);

#endif
