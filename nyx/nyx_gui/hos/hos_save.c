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

#include <string.h>

#include <bdk.h>
#include <libs/fatfs/diskio.h>
#include <libs/fatfs/ff.h>

#include "hos.h"
#include "hos_save.h"

// A raw emuMMC keeps BOOT0 and BOOT1 ahead of its GPP, 4 MiB each.
#define EMUMMC_GPP_OFFSET 0x4000

// Finds SYSTEM in the GPT of a raw emuMMC partition. Partition sectors are relative to the emuMMC GPP.
static int _emu_system_part(u32 gpp, emmc_part_t *part)
{
	gpt_t *gpt = malloc(sizeof(gpt_t));
	if (!gpt)
		return 1;

	int res = 1;
	if (!sdmmc_storage_read(&sd_storage, gpp + 1, sizeof(gpt_t) / SDMMC_DAT_BLOCKSIZE, gpt) &&
		!memcmp(&gpt->header.signature, "EFI PART", 8))
	{
		for (u32 i = 0; i < gpt->header.num_part_ents && i < 128; i++)
		{
			char name[37] = {0};
			for (u32 c = 0; c < 36 && gpt->entries[i].name[c]; c++)
				name[c] = gpt->entries[i].name[c];

			if (!strcmp(name, "SYSTEM"))
			{
				memset(part, 0, sizeof(*part));
				part->lba_start = gpt->entries[i].lba_start;
				part->lba_end = gpt->entries[i].lba_end;
				strcpy(part->name, name);
				res = 0;
				break;
			}
		}
	}

	free(gpt);

	return res;
}

// Reads a whole system save container from the SYSTEM partition, of the raw emuMMC at emu_sector or of the
// sysMMC when it is 0. The SD card must be up for an emuMMC. The caller frees the buffer.
void *hos_system_save_read(u64 save_id, u32 emu_sector, u32 *size)
{
	void *buf = NULL;
	*size = 0;

	if (emmc_initialize(false))
		return NULL;

	if (hos_bis_keygen())
	{
		emmc_end();
		return NULL;
	}

	emmc_set_partition(EMMC_GPP);
	LIST_INIT(gpt);
	emmc_gpt_parse(&gpt);

	emmc_part_t emu_system;
	emmc_part_t *system = NULL;
	u32 emu_offset = 0;
	if (emu_sector)
	{
		emu_offset = emu_sector + EMUMMC_GPP_OFFSET;
		if (!_emu_system_part(emu_offset, &emu_system))
			system = &emu_system;
	}
	else
		system = emmc_part_find(&gpt, "SYSTEM");
	if (!system)
		goto out;

	nx_emmc_bis_init(system, true, emu_offset);
	u32 sectors = system->lba_end - system->lba_start + 1;
	disk_set_info(DRIVE_BIS, SET_SECTOR_COUNT, &sectors);

	FATFS fs;
	if (f_mount(&fs, "bis:", 1))
		goto out_bis;

	char path[40];
	s_printf(path, "bis:save/%08X%08X", (u32)(save_id >> 32), (u32)save_id);

	FIL fp;
	if (!f_open(&fp, path, FA_READ))
	{
		u32 len = f_size(&fp);
		buf = malloc(ALIGN(len, SZ_4K));

		UINT got = 0;
		if (buf && !f_read(&fp, buf, len, &got) && got == len)
			*size = len;
		else
		{
			free(buf);
			buf = NULL;
		}
		f_close(&fp);
	}

	f_mount(NULL, "bis:", 1);

out_bis:
	nx_emmc_bis_end();

out:
	emmc_gpt_free(&gpt);
	emmc_end();
	hos_bis_keys_clear();

	return buf;
}
