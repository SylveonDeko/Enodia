/*
 * HOS save container reader
 *
 * Copyright (c) 2018, SciresM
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
 *
 * The save structure layouts and the remap, duplex, journal and allocation
 * table logic are based on hactool's save.h and save.c by SciresM
 * (https://github.com/SciresM/hactool), used under the ISC License:
 *
 * ISC License
 *
 * Copyright (c) 2018, SciresM
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include <stdlib.h>
#include <string.h>

#include "hos_save_fs.h"

#define SAVE_HEADER_SIZE 0x4000
#define SAVE_LIST_ENTRY  0x60

#define MAGIC_DISF 0x46534944
#define MAGIC_DPFS 0x53465044
#define MAGIC_IVFC 0x43465649
#define MAGIC_JNGL 0x4C474E4A
#define MAGIC_SAVE 0x45564153
#define MAGIC_RMAP 0x50414D52

typedef struct __attribute__((packed))
{
	u32 magic;
	u32 version;
	u8  hash[0x20];
	u64 file_map_entry_offset;
	u64 file_map_entry_size;
	u64 meta_map_entry_offset;
	u64 meta_map_entry_size;
	u64 file_map_data_offset;
	u64 file_map_data_size;
	u64 duplex_l1_offset_a;
	u64 duplex_l1_offset_b;
	u64 duplex_l1_size;
	u64 duplex_data_offset_a;
	u64 duplex_data_offset_b;
	u64 duplex_data_size;
	u64 journal_data_offset;
	u64 journal_data_size_a;
	u64 journal_data_size_b;
	u64 journal_size;
	u64 duplex_master_offset_a;
	u64 duplex_master_offset_b;
	u64 duplex_master_size;
	u64 ivfc_master_hash_offset_a;
	u64 ivfc_master_hash_offset_b;
	u64 ivfc_master_hash_size;
	u64 journal_map_table_offset;
	u64 journal_map_table_size;
	u64 journal_physical_bitmap_offset;
	u64 journal_physical_bitmap_size;
	u64 journal_virtual_bitmap_offset;
	u64 journal_virtual_bitmap_size;
	u64 journal_free_bitmap_offset;
	u64 journal_free_bitmap_size;
	u64 ivfc_l1_offset;
	u64 ivfc_l1_size;
	u64 ivfc_l2_offset;
	u64 ivfc_l2_size;
	u64 ivfc_l3_offset;
	u64 ivfc_l3_size;
	u64 fat_offset;
	u64 fat_size;
	u64 duplex_index;
	u64 fat_ivfc_master_hash_a;
	u64 fat_ivfc_master_hash_b;
	u64 fat_ivfc_l1_offset;
	u64 fat_ivfc_l1_size;
	u64 fat_ivfc_l2_offset;
	u64 fat_ivfc_l2_size;
	u8  rsvd[0x70];
} save_layout_t;

typedef struct __attribute__((packed))
{
	u64 offset;
	u64 length;
	u32 block_size_power;
} save_duplex_info_t;

typedef struct __attribute__((packed))
{
	u64 logical_offset;
	u64 hash_data_size;
	u32 block_size;
	u32 rsvd;
} save_ivfc_level_t;

typedef struct __attribute__((packed))
{
	u32 magic;
	u32 id;
	u32 master_hash_size;
	u32 num_levels;
	save_ivfc_level_t levels[6];
	u8  salt[0x20];
} save_ivfc_t;

typedef struct __attribute__((packed))
{
	u32 magic;
	u32 version;
	u32 map_entry_count;
	u32 map_segment_count;
	u32 segment_bits;
	u8  rsvd[0x2C];
} save_remap_hdr_t;

typedef struct __attribute__((packed))
{
	u8  cmac[0x10];
	u8  rsvd0[0xF0];
	save_layout_t layout;
	u32 duplex_magic;
	u32 duplex_version;
	save_duplex_info_t duplex[3];
	save_ivfc_t data_ivfc;
	u32 rsvd1;
	u32 journal_magic;
	u32 journal_version;
	u64 journal_total_size;
	u64 journal_size;
	u64 journal_block_size;
	u32 map_version;
	u32 map_main_data_block_count;
	u32 map_journal_block_count;
	u32 map_rsvd;
	u8  rsvd2[0x1D0];
	u32 save_magic;
	u32 save_version;
	u64 save_block_count;
	u64 save_block_size;
	u64 fat_block_size;
	u64 fat_table_offset;
	u32 fat_table_block_count;
	u32 fat_rsvd0;
	u64 fat_data_offset;
	u32 fat_data_block_count;
	u32 fat_rsvd1;
	u32 fat_directory_table_block;
	u32 fat_file_table_block;
	save_remap_hdr_t main_remap;
	save_remap_hdr_t meta_remap;
	u64 rsvd3;
	u8  extra_data[0x70];
	u8  rsvd4[0x390];
	save_ivfc_t fat_ivfc;
} save_header_t;

_Static_assert(__builtin_offsetof(save_header_t, layout) == 0x100, "save layout offset");
_Static_assert(__builtin_offsetof(save_header_t, rsvd1) == 0x404, "save ivfc size");
_Static_assert(__builtin_offsetof(save_header_t, save_magic) == 0x608, "save fs header offset");
_Static_assert(__builtin_offsetof(save_header_t, rsvd3) == 0x6D0, "save remap offset");
_Static_assert(sizeof(save_header_t) == 0xB98, "save header size");

typedef struct __attribute__((packed))
{
	u64 virtual_offset;
	u64 physical_offset;
	u64 size;
	u32 alignment;
	u32 rsvd;
} save_remap_entry_t;

typedef struct __attribute__((packed))
{
	u32 parent;
	char name[0x40];
	u32 next_sibling;
	u32 start_block;
	u64 length;
	u32 rsvd[2];
	u32 next;
} save_list_entry_t;

_Static_assert(sizeof(save_list_entry_t) == SAVE_LIST_ENTRY, "save list entry size");

#define HDR(fs) ((const save_header_t *)(fs)->hdr)

static int _remap_read(const u8 *entries, u32 count, const u8 *base, u64 base_size, u64 base_offset,
	void *out, u64 offset, u32 size)
{
	const save_remap_entry_t *map = (const save_remap_entry_t *)entries;
	u8 *dst = out;

	while (size)
	{
		const save_remap_entry_t *e = NULL;
		for (u32 i = 0; i < count; i++)
		{
			if (offset >= map[i].virtual_offset && offset < map[i].virtual_offset + map[i].size)
			{
				e = &map[i];
				break;
			}
		}
		if (!e)
			return 1;

		u64 pos = offset - e->virtual_offset;
		u32 len = MIN((u64)size, e->size - pos);
		u64 phys = base_offset + e->physical_offset + pos;
		if (phys + len > base_size)
			return 1;

		memcpy(dst, base + phys, len);
		dst += len;
		offset += len;
		size -= len;
	}

	return 0;
}

static int _data_remap_read(save_fs_t *fs, void *out, u64 offset, u32 size)
{
	return _remap_read(fs->data_remap, fs->data_remap_count, fs->img, fs->img_size,
		HDR(fs)->layout.file_map_data_offset, out, offset, size);
}

static int _meta_remap_read(save_fs_t *fs, void *out, u64 offset, u32 size)
{
	return _remap_read(fs->meta_remap, fs->meta_remap_count, fs->duplex_data, fs->duplex_data_size, 0, out, offset, size);
}

// Bitmaps are u32 words with the first block in the top bit, a set bit picks copy B.
static bool _bitmap_test(const u8 *bitmap, u32 bit)
{
	u32 word;
	memcpy(&word, bitmap + (bit >> 5) * 4, 4);

	return word & (0x80000000u >> (bit & 31));
}

// Merges copies A and B of a duplex layer into one buffer, block by block as the bitmap picks them.
static int _duplex_merge(save_fs_t *fs, u8 *out, u64 offset_a, u64 offset_b, u64 size, u32 block_power,
	const u8 *bitmap, u64 bitmap_bits)
{
	u32 block_size = 1u << block_power;
	for (u64 pos = 0; pos < size; pos += block_size)
	{
		u32 block = pos >> block_power;
		if (block >= bitmap_bits)
			return 1;

		u32 len = MIN((u64)block_size, size - pos);
		u64 src = (_bitmap_test(bitmap, block) ? offset_b : offset_a) + pos;
		if (_data_remap_read(fs, out + pos, src, len))
			return 1;
	}

	return 0;
}

static int _journal_read(save_fs_t *fs, void *out, u64 offset, u32 size)
{
	u8 *dst = out;
	while (size)
	{
		u32 block = offset / fs->journal_block_size;
		u32 pos = offset % fs->journal_block_size;
		if (block >= fs->journal_blocks)
			return 1;

		u32 len = MIN(size, fs->journal_block_size - pos);
		u64 phys = (u64)(fs->journal_map[block * 2] & 0x7FFFFFFF) * fs->journal_block_size + pos;
		if (_data_remap_read(fs, dst, fs->journal_data_offset + phys, len))
			return 1;

		dst += len;
		offset += len;
		size -= len;
	}

	return 0;
}

// Allocation table entries are indexed by block + 1. A range entry has bit 31 set in next.
static int _fat_segment(save_fs_t *fs, u32 block, u32 *length, u32 *next)
{
	u32 idx = block + 1;
	if ((idx + 2) * 8 > fs->fat_size)
		return 1;

	u32 e[4];
	memcpy(e, fs->fat + idx * 8, sizeof(e));

	*length = (e[1] & 0x80000000) ? e[3] - idx + 1 : 1;
	*next = (e[1] & 0x7FFFFFFF) ? (e[1] & 0x7FFFFFFF) - 1 : 0xFFFFFFFF;

	return 0;
}

// Reads from a FAT chain as one contiguous stream.
static int _chain_read(save_fs_t *fs, u32 start_block, void *out, u64 offset, u32 size)
{
	u8 *dst = out;
	u32 block = start_block;
	u64 chain_pos = 0;
	u32 guard = fs->fat_size / 8;

	while (size && block != 0xFFFFFFFF && guard--)
	{
		u32 length, next;
		if (_fat_segment(fs, block, &length, &next))
			return 1;

		u64 seg_bytes = (u64)length * fs->block_size;
		if (offset < chain_pos + seg_bytes)
		{
			u64 in_seg = offset - chain_pos;
			u32 len = MIN((u64)size, seg_bytes - in_seg);
			u64 phys = (u64)block * fs->block_size + in_seg;
			if (_journal_read(fs, dst, fs->data_level_offset + phys, len))
				return 1;

			dst += len;
			offset += len;
			size -= len;
		}

		chain_pos += seg_bytes;
		block = next;
	}

	return size ? 1 : 0;
}

int save_fs_open(save_fs_t *fs, const u8 *img, u32 img_size, save_fs_sha256_t sha256)
{
	memset(fs, 0, sizeof(*fs));
	fs->img = img;
	fs->img_size = img_size;

	if (img_size < SAVE_HEADER_SIZE * 2)
		return 1;

	// Header A unless its hash is off, then header B.
	for (u32 i = 0; i < 2 && !fs->hdr; i++)
	{
		const u8 *hdr = img + i * SAVE_HEADER_SIZE;
		const save_header_t *h = (const save_header_t *)hdr;
		if (h->layout.magic != MAGIC_DISF || h->duplex_magic != MAGIC_DPFS || h->data_ivfc.magic != MAGIC_IVFC ||
			h->journal_magic != MAGIC_JNGL || h->save_magic != MAGIC_SAVE ||
			h->main_remap.magic != MAGIC_RMAP || h->meta_remap.magic != MAGIC_RMAP)
			continue;

		u8 hash[0x20];
		sha256(hash, hdr + 0x300, 0x3D00);
		if (!memcmp(hash, h->layout.hash, sizeof(hash)))
			fs->hdr = hdr;
	}
	if (!fs->hdr)
		return 2;

	const save_header_t *h = HDR(fs);
	const save_layout_t *l = &h->layout;

	fs->data_remap = img + l->file_map_entry_offset;
	fs->data_remap_count = h->main_remap.map_entry_count;
	fs->meta_remap = img + l->meta_map_entry_offset;
	fs->meta_remap_count = h->meta_remap.map_entry_count;
	if (l->file_map_entry_offset + (u64)fs->data_remap_count * sizeof(save_remap_entry_t) > img_size ||
		l->meta_map_entry_offset + (u64)fs->meta_remap_count * sizeof(save_remap_entry_t) > img_size)
		return 3;

	// The master bitmap in the header picks the level 1 copies, level 1 then picks the data copies.
	const u8 *master = fs->hdr + (l->duplex_index == 1 ? l->duplex_master_offset_b : l->duplex_master_offset_a);
	u8 *level1 = malloc(l->duplex_l1_size);
	fs->duplex_data_size = l->duplex_data_size;
	fs->duplex_data = malloc(fs->duplex_data_size);
	if (!level1 || !fs->duplex_data)
	{
		free(level1);
		return 4;
	}

	int res = _duplex_merge(fs, level1, l->duplex_l1_offset_a, l->duplex_l1_offset_b, l->duplex_l1_size,
		h->duplex[1].block_size_power, master, l->duplex_master_size * 8);
	if (!res)
		res = _duplex_merge(fs, fs->duplex_data, l->duplex_data_offset_a, l->duplex_data_offset_b, l->duplex_data_size,
			h->duplex[2].block_size_power, level1, l->duplex_l1_size * 8);
	free(level1);
	if (res)
		return 5;

	fs->journal_blocks = h->map_main_data_block_count;
	fs->journal_block_size = h->journal_block_size;
	fs->journal_data_offset = l->journal_data_offset;
	fs->journal_map = malloc(l->journal_map_table_size);
	if (!fs->journal_map || !fs->journal_block_size || (u64)fs->journal_blocks * 8 > l->journal_map_table_size ||
		_meta_remap_read(fs, fs->journal_map, l->journal_map_table_offset, l->journal_map_table_size))
		return 6;

	// The data IVFC has 5 levels, its last level header locates the file data.
	fs->data_level_offset = h->data_ivfc.levels[3].logical_offset;

	u64 fat_offset = l->fat_offset;
	u64 fat_size = l->fat_size;
	if (l->version >= 0x50000)
	{
		fat_offset = h->fat_ivfc.levels[2].logical_offset;
		fat_size = h->fat_ivfc.levels[2].hash_data_size;
	}
	fs->fat_size = fat_size;
	fs->fat = malloc(fat_size);
	if (!fs->fat || _meta_remap_read(fs, fs->fat, fat_offset, fat_size))
		return 7;

	fs->block_size = h->save_block_size;
	if (!fs->block_size)
		return 8;

	return 0;
}

int save_fs_read_file(save_fs_t *fs, const char *name, u8 **data, u32 *size)
{
	u32 table = HDR(fs)->fat_file_table_block;
	save_list_entry_t entry;

	// Entry 1 heads the used list, files hang off it through next.
	if (_chain_read(fs, table, &entry, SAVE_LIST_ENTRY, sizeof(entry)))
		return 1;

	u32 capacity;
	if (_chain_read(fs, table, &capacity, 4, 4))
		return 1;

	u32 index = entry.next;
	while (index && index <= capacity)
	{
		if (_chain_read(fs, table, &entry, (u64)index * SAVE_LIST_ENTRY, sizeof(entry)))
			return 1;

		entry.name[sizeof(entry.name) - 1] = 0;
		if (!name || !strcmp(entry.name, name))
		{
			*size = entry.length;
			*data = malloc(entry.length ? entry.length : 1);
			if (!*data)
				return 2;

			if (entry.length && _chain_read(fs, entry.start_block, *data, 0, entry.length))
			{
				free(*data);
				*data = NULL;
				return 3;
			}

			return 0;
		}

		index = entry.next;
	}

	return 4;
}

void save_fs_close(save_fs_t *fs)
{
	free(fs->duplex_data);
	free(fs->journal_map);
	free(fs->fat);
	memset(fs, 0, sizeof(*fs));
}
