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

#include "../config.h"
#include "hos.h"
#include "hos_save.h"
#include "pkg1.h"

// A raw emuMMC keeps BOOT0 and BOOT1 ahead of its GPP, 4 MiB each
#define EMUMMC_GPP_OFFSET 0x4000
#define EMUMMC_FILE_PARTS 32

typedef int (*gpp_read_t)(u32 sector, u32 count, void *buf);

static u32 raw_gpp_offset;
static FIL *file_parts;
static u32 file_part_count;
static u32 file_part_sectors;

static int _raw_gpp_read(u32 sector, u32 count, void *buf)
{
	return sdmmc_storage_read(&sd_storage, raw_gpp_offset + sector, count, buf);
}

static int _file_gpp_read(u32 sector, u32 count, void *buf)
{
	u8 *dst = buf;

	while (count)
	{
		u32 part = sector / file_part_sectors;
		u32 offset = sector % file_part_sectors;
		u32 chunk = MIN(count, file_part_sectors - offset);
		UINT got = 0;

		if (part >= file_part_count || f_lseek(&file_parts[part], (u64)offset << 9) ||
			f_read(&file_parts[part], dst, chunk << 9, &got) || got != chunk << 9)
			return 1;

		dst += chunk << 9;
		sector += chunk;
		count -= chunk;
	}

	return 0;
}

// Opens the GPP image files of a file based emuMMC, emuMMC/XX/eMMC/00 onwards
static bool _file_parts_open(const char *emu_path)
{
	char path[128];

	file_parts = zalloc(sizeof(FIL) * EMUMMC_FILE_PARTS);
	if (!file_parts)
		return false;

	file_part_count = 0;
	for (u32 i = 0; i < EMUMMC_FILE_PARTS; i++)
	{
		s_printf(path, "%s/eMMC/%02d", emu_path, i);
		if (f_open(&file_parts[i], path, FA_READ))
			break;
		file_part_count++;
	}

	if (file_part_count)
		file_part_sectors = f_size(&file_parts[0]) >> 9;

	return file_part_count && file_part_sectors;
}

static void _file_parts_close()
{
	if (!file_parts)
		return;

	for (u32 i = 0; i < file_part_count; i++)
		f_close(&file_parts[i]);

	free(file_parts);
	file_parts = NULL;
	file_part_count = 0;
}

// Finds SYSTEM in the GPT of an emuMMC image
static int _emu_system_part(gpp_read_t read, emmc_part_t *part)
{
	gpt_t *gpt = malloc(sizeof(gpt_t));
	if (!gpt)
		return 1;

	int res = 1;
	if (!read(1, sizeof(gpt_t) / SDMMC_DAT_BLOCKSIZE, gpt) &&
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

// Reads a whole system save container from SYSTEM, of the emuMMC at emu_sector or in the files at emu_path, or of the sysMMC when neither is set
void *hos_system_save_read(u64 save_id, u32 emu_sector, const char *emu_path, u32 *size)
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
	gpp_read_t reader = NULL;
	if (emu_sector)
	{
		raw_gpp_offset = emu_sector + EMUMMC_GPP_OFFSET;
		reader = _raw_gpp_read;
	}
	else if (emu_path)
	{
		if (!_file_parts_open(emu_path))
			goto out;
		reader = _file_gpp_read;
	}

	if (reader)
	{
		if (!_emu_system_part(reader, &emu_system))
			system = &emu_system;
	}
	else
		system = emmc_part_find(&gpt, "SYSTEM");
	if (!system)
		goto out;

	nx_emmc_bis_init(system, true, 0);
	nx_emmc_bis_set_reader(reader);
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
	_file_parts_close();
	emmc_gpt_free(&gpt);
	emmc_end();
	hos_bis_keys_clear();

	return buf;
}

static void _check_pkg1(const u8 *boot0, hos_boot_check_t *c)
{
	const u8 *pkg1 = boot0 + (h_cfg.t210b01 ? sizeof(bl_hdr_t210b01_t) : 0);

	memcpy(c->pkg1_date, ((pk1_hdr_t *)pkg1)->timestamp, 14);
	c->pkg1_date[14] = 0;
	c->pkg1_read = true;
}

static void _check_gpt(gpp_read_t read, hos_boot_check_t *c)
{
	static const char * const needed[] = { "PRODINFO", "PRODINFOF", "SAFE", "SYSTEM", "USER" };

	gpt_t *gpt = malloc(sizeof(gpt_t));
	if (!gpt)
		return;

	if (read(1, sizeof(gpt_t) / SDMMC_DAT_BLOCKSIZE, gpt) || memcmp(&gpt->header.signature, "EFI PART", 8))
		goto out;

	c->gpt = true;
	c->sectors = gpt->header.alt_lba + 1;

	u32 found = 0;
	for (u32 i = 0; i < gpt->header.num_part_ents && i < 128; i++)
	{
		char name[37] = {0};
		for (u32 k = 0; k < 36 && gpt->entries[i].name[k]; k++)
			name[k] = gpt->entries[i].name[k];

		for (u32 k = 0; k < ARRAY_SIZE(needed); k++)
			if (!strcmp(name, needed[k]) && gpt->entries[i].lba_end < c->sectors)
				found |= BIT(k);
	}
	c->parts = found == BIT(ARRAY_SIZE(needed)) - 1;

	gpt_header_t *hdr = (gpt_header_t *)gpt;
	if (!read(c->sectors - 1, 1, hdr) && !memcmp(&hdr->signature, "EFI PART", 8))
		c->gpt_backup = true;

out:
	free(gpt);
}

#define SYSVER_TID  0x0100000000000809ull
#define NCA_HDR_SZ  0xC00
#define NCA_READ_MAX 0x400

static bool _ctr_read(FIL *fp, u64 off, u32 size, const u8 *sec_ctr, u8 *out)
{
	u64 start = off & ~0xFull;
	u32 len = ALIGN(off + size - start, 0x10);
	if (len > NCA_READ_MAX)
		return false;

	u8 *buf = malloc(NCA_READ_MAX);
	u8 *ctr = malloc(SE_AES_BLOCK_SIZE);
	UINT got = 0;
	bool ok = !f_lseek(fp, start) && !f_read(fp, buf, len, &got) && got == len;

	if (ok)
	{
		u64 blk = start >> 4;
		for (u32 i = 0; i < 8; i++)
		{
			ctr[i] = sec_ctr[7 - i];
			ctr[15 - i] = blk & 0xFF;
			blk >>= 8;
		}
		ok = !se_aes_crypt_ctr(6, buf, buf, len, ctr);
		memcpy(out, buf + (off - start), size);
	}

	free(ctr);
	free(buf);

	return ok;
}

static bool _sysver_parse(FIL *fp, u8 *hdr, hos_boot_check_t *c)
{
	u8 gen = MAX(hdr[0x206], hdr[0x220]);
	u8 key[SE_KEY_128_SIZE];
	if (hos_nca_key_area_keygen(gen ? gen - 1 : 0, hdr[0x207], hdr + 0x300 + 2 * SE_KEY_128_SIZE, key))
		return false;
	memset(key, 0, sizeof(key));

	u8 *fsh = hdr + 0x400;
	u8 *ivfc = fsh + 0x8;
	if (fsh[4] != 3 || memcmp(ivfc, "IVFC", 4))
		return false;

	u64 romfs = (u64)*(u32 *)(hdr + 0x240) * 0x200 + *(u64 *)(ivfc + 0x10 + 5 * 0x18);
	const u8 *sec_ctr = fsh + 0x140;

	u64 rhdr[10];
	if (!_ctr_read(fp, romfs, sizeof(rhdr), sec_ctr, (u8 *)rhdr) || rhdr[0] != 0x50)
		return false;

	if (rhdr[8] > NCA_READ_MAX - 0x10)
		return false;

	u8 *meta = malloc(NCA_READ_MAX);
	u64 data = 0;
	bool found = false;
	if (_ctr_read(fp, romfs + rhdr[7], rhdr[8], sec_ctr, meta))
	{
		for (u32 off = 0; off + 0x20 <= rhdr[8] && !found;)
		{
			u32 name_len = *(u32 *)(meta + off + 0x1C);
			if (off + 0x20 + name_len > rhdr[8])
				break;

			if (name_len == 4 && !memcmp(meta + off + 0x20, "file", 4) && *(u64 *)(meta + off + 0x10) >= 0x80)
			{
				data = *(u64 *)(meta + off + 0x8);
				found = true;
			}
			off += 0x20 + ALIGN(name_len, 4);
		}
	}
	free(meta);
	if (!found)
		return false;

	u8 *ver = malloc(0x100);
	bool ok = _ctr_read(fp, romfs + rhdr[9] + data, 0x100, sec_ctr, ver);
	if (ok)
	{
		c->fw = (ver[0] << 24) | (ver[1] << 16) | (ver[2] << 8);
		memcpy(c->fw_str, ver + 0x68, sizeof(c->fw_str) - 1);
		c->fw_str[sizeof(c->fw_str) - 1] = 0;
	}
	free(ver);

	return ok;
}

static int _nca_hdr_decrypt(u8 *dst, u8 *src)
{
	u8 tweak[SE_AES_BLOCK_SIZE] __attribute__((aligned(4)));

	for (u32 i = 0; i < NCA_HDR_SZ / 0x200; i++)
		if (se_aes_crypt_xts_sec_nx(9, 6, DECRYPT, i, tweak, true, 0, dst + i * 0x200, src + i * 0x200, 0x200))
			return 1;

	return 0;
}

static void _check_sysver(hos_boot_check_t *c)
{
	if (hos_nca_header_keygen())
		return;

	DIR dir;
	FILINFO fno;
	u8 *hdr = malloc(NCA_HDR_SZ);
	u8 *enc = malloc(NCA_HDR_SZ);
	char path[80];

	if (!f_opendir(&dir, "bis:Contents/registered"))
	{
		while (!c->fw && !f_readdir(&dir, &fno) && fno.fname[0])
		{
			if ((!(fno.fattrib & AM_DIR) && fno.fsize < NCA_HDR_SZ) || strlen(fno.fname) > 60)
				continue;

			s_printf(path, (fno.fattrib & AM_DIR) ? "bis:Contents/registered/%s/00" : "bis:Contents/registered/%s", fno.fname);
			FIL fp;
			if (f_open(&fp, path, FA_READ))
				continue;

			UINT got = 0;
			if (!f_read(&fp, enc, NCA_HDR_SZ, &got) && got == NCA_HDR_SZ &&
				!_nca_hdr_decrypt(hdr, enc) &&
				!memcmp(hdr + 0x200, "NCA3", 4) && *(u64 *)(hdr + 0x210) == SYSVER_TID)
			{
				_sysver_parse(&fp, hdr, c);
				hos_nca_header_keygen();
			}
			f_close(&fp);
		}
		f_closedir(&dir);
	}

	free(enc);
	free(hdr);
	hos_nca_keys_clear();
}

static void _check_system(gpp_read_t read, hos_boot_check_t *c)
{
	emmc_part_t system;
	if (_emu_system_part(read, &system))
		return;

	nx_emmc_bis_init(&system, true, 0);
	nx_emmc_bis_set_reader(read);
	u32 sectors = system.lba_end - system.lba_start + 1;
	disk_set_info(DRIVE_BIS, SET_SECTOR_COUNT, &sectors);

	FATFS fs;
	if (!f_mount(&fs, "bis:", 1))
	{
		FILINFO fno;
		c->system = !f_stat("bis:Contents/registered", &fno);
		if (c->system)
			_check_sysver(c);
		f_mount(NULL, "bis:", 1);
	}

	nx_emmc_bis_end();
}

static int _emmc_gpp_read(u32 sector, u32 count, void *buf)
{
	return sdmmc_storage_read(&emmc_storage, sector, count, buf);
}

// Reads the BOOT0 package1 date of the sysMMC, or of the emuMMC at emu_sector or in emu_path, and checks its GPP
int hos_boot_check(u32 emu_sector, const char *emu_path, hos_boot_check_t *c)
{
	memset(c, 0, sizeof(*c));

	u8 *boot0 = malloc(PKG1_BOOTLOADER_SIZE);
	if (!boot0)
		return 1;

	if (emmc_initialize(false))
	{
		free(boot0);
		return 1;
	}

	gpp_read_t reader = _emmc_gpp_read;
	if (emu_sector)
	{
		if (sdmmc_storage_read(&sd_storage, emu_sector + PKG1_BOOTLOADER_MAIN_OFFSET,
			PKG1_BOOTLOADER_SIZE / EMMC_BLOCKSIZE, boot0))
			goto out;
		_check_pkg1(boot0, c);

		raw_gpp_offset = emu_sector + EMUMMC_GPP_OFFSET;
		reader = _raw_gpp_read;
	}
	else if (emu_path)
	{
		char path[128];
		s_printf(path, "%s/eMMC/BOOT0", emu_path);

		FIL fp;
		UINT got = 0;
		if (!f_open(&fp, path, FA_READ))
		{
			if (!f_lseek(&fp, (u64)PKG1_BOOTLOADER_MAIN_OFFSET * EMMC_BLOCKSIZE) &&
				!f_read(&fp, boot0, PKG1_BOOTLOADER_SIZE, &got) && got == PKG1_BOOTLOADER_SIZE)
				_check_pkg1(boot0, c);
			f_close(&fp);
		}

		if (!_file_parts_open(emu_path))
			goto out;
		for (u32 i = 0; i < file_part_count; i++)
			c->have += f_size(&file_parts[i]) >> 9;
		reader = _file_gpp_read;
	}
	else
	{
		emmc_set_partition(EMMC_BOOT0);
		if (!sdmmc_storage_read(&emmc_storage, PKG1_BOOTLOADER_MAIN_OFFSET, PKG1_BOOTLOADER_SIZE / EMMC_BLOCKSIZE, boot0))
			_check_pkg1(boot0, c);
		emmc_set_partition(EMMC_GPP);
	}

	_check_gpt(reader, c);

	if (c->gpt && !hos_bis_keygen())
	{
		_check_system(reader, c);
		hos_bis_keys_clear();
	}

out:
	_file_parts_close();
	emmc_end();
	free(boot0);

	return 0;
}
