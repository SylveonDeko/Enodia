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
#include <libs/fatfs/ff.h>

#include "gui.h"
#include "gui_bootcheck.h"
#include "fe_emummc_tools.h"
#include "../hos/hos_save.h"
#include "../hos/pkg1.h"

#define PKG3_PATH  "atmosphere/package3"
#define PKG3_MAGIC 0x30535346

typedef struct _pkg3_meta_t
{
	u32 magic;
	u32 size;
	u32 crt0_off;
	u32 cnt_off;
	u32 cnt_count;
	u32 hos_ver;
	u32 version;
	u32 git_rev;
} pkg3_meta_t;

static bool _pkg3_read(pkg3_meta_t *meta)
{
	FIL fp;
	if (f_open(&fp, PKG3_PATH, FA_READ))
		return false;

	u32 off = 0;
	UINT got = 0;
	bool ok = !f_lseek(&fp, 4) && !f_read(&fp, &off, 4, &got) && got == 4 &&
		!f_lseek(&fp, off) && !f_read(&fp, meta, sizeof(*meta), &got) && got == sizeof(*meta) &&
		meta->magic == PKG3_MAGIC;
	f_close(&fp);

	return ok;
}

static void _fw_str(char *out, u32 v)
{
	s_printf(out, "%d.%d.%d", v >> 24, (v >> 16) & 0xFF, (v >> 8) & 0xFF);
}

static void _append(char *txt, const char *line)
{
	strcat(txt, line);
	strcat(txt, "\n");
}

static void _firmware_lines(char *txt, const hos_boot_check_t *c, const pkg3_meta_t *meta, bool ams)
{
	char line[160], a[16];
	u32 min = 0, max = 0;
	bool known = c->pkg1_read && pkg1_fw_range(c->pkg1_date, &min, &max);

	if (c->fw)
	{
		min = max = c->fw;
		_fw_str(a, c->fw);
		s_printf(line, "Firmware: %s", c->fw_str[0] ? c->fw_str : a);
	}
	else if (known)
		s_printf(line, "Firmware: %d.x", min >> 24);
	else
		strcpy(line, "#FFDD00 Couldn't read the firmware version.#");
	_append(txt, line);

	if (c->pkg1_read && !known)
	{
		_append(txt, "#FF3C28 Enodia doesn't know this firmware. Update Enodia.#");
		return;
	}
	if (!min)
		return;

	if (!ams)
	{
		_append(txt, "#FFDD00 "PKG3_PATH" not found.#");
		return;
	}

	_fw_str(a, meta->hos_ver);
	if (min > meta->hos_ver)
		s_printf(line, "#FF3C28 Won't boot. This Atmosphère stops at %s.#", a);
	else if (max > meta->hos_ver)
		s_printf(line, "#FFDD00 Atmosphère stops at %s. Update it if the firmware is newer.#", a);
	else
		strcpy(line, "#96FF00 Atmosphère supports this firmware.#");
	_append(txt, line);
}

static void _health_lines(char *txt, const hos_boot_check_t *c)
{
	char line[128];

	if (!c->gpt)
	{
		_append(txt, "#FF3C28 No partition table. The image is corrupt.#");
		return;
	}

	bool ok = true;
	if (!c->parts)
	{
		_append(txt, "#FF3C28 System partitions are missing.#");
		ok = false;
	}
	if (c->have && c->have < c->sectors)
	{
		s_printf(line, "#FF3C28 The image is %d MiB short. It looks truncated.#", (c->sectors - c->have) >> 11);
		_append(txt, line);
		ok = false;
	}
	else if (!c->gpt_backup)
	{
		_append(txt, "#FF3C28 The backup partition table is missing. The image looks truncated.#");
		ok = false;
	}
	if (!c->system)
	{
		_append(txt, "#FF3C28 SYSTEM can't be read.#");
		ok = false;
	}

	if (ok)
		_append(txt, "#96FF00 The image looks intact.#");
}

lv_result_t create_window_boot_check(lv_obj_t *btn)
{
	lv_obj_t *win = nyx_create_standard_window(SYMBOL_OK" Boot Check", NULL);
	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(win, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
	lv_obj_set_style_pad_top(win, LV_DPI / 6, 0);

	lv_obj_t *col_l = nyx_section_create(win, "sysMMC", (LV_HOR_RES / 9) * 4);
	lv_obj_t *col_r = nyx_section_create(win, "emuMMC", (LV_HOR_RES / 9) * 4);

	lv_obj_t *lbl_l = nyx_label_create(col_l, "Checking...");
	lv_obj_t *lbl_r = nyx_label_create(col_r, "Checking...");
	lv_obj_set_width(lbl_l, LV_PCT(100));
	lv_obj_set_width(lbl_r, LV_PCT(100));
	lv_label_set_long_mode(lbl_l, LV_LABEL_LONG_MODE_WRAP);
	lv_label_set_long_mode(lbl_r, LV_LABEL_LONG_MODE_WRAP);
	lv_refr_now(NULL);

	char *txt_l = zalloc(SZ_4K);
	char *txt_r = zalloc(SZ_4K);

	bool mounted = sd_get_card_mounted();
	if (!mounted && sd_mount())
	{
		lv_label_set_text(lbl_l, "#FFDD00 Failed to mount the SD card.#");
		lv_label_set_text(lbl_r, "");
		goto out;
	}

	pkg3_meta_t meta;
	bool ams = _pkg3_read(&meta);
	if (ams)
	{
		char v[16], h[16], line[96];
		s_printf(v, "%d.%d.%d", meta.version >> 24, (meta.version >> 16) & 0xFF, (meta.version >> 8) & 0xFF);
		_fw_str(h, meta.hos_ver);
		s_printf(line, "Atmosphère %s, firmware up to %s", v, h);
		_append(txt_l, line);
		_append(txt_r, line);
	}

	hos_boot_check_t c;
	if (hos_boot_check(0, NULL, &c))
		_append(txt_l, "#FFDD00 Couldn't read the eMMC.#");
	else
		_firmware_lines(txt_l, &c, &meta, ams);

	emummc_cfg_t emu;
	load_emummc_cfg(&emu);
	if (!emu.enabled || (!emu.sector && !emu.path))
		_append(txt_r, "emuMMC is off.");
	else
	{
		char line[160];
		if (emu.sector)
			s_printf(line, "Partition at sector 0x%X", emu.sector);
		else
			s_printf(line, "Files in %s", emu.path);
		_append(txt_r, line);

		if (hos_boot_check(emu.sector, emu.sector ? NULL : emu.path, &c))
			_append(txt_r, "#FFDD00 Couldn't read the emuMMC.#");
		else
		{
			_firmware_lines(txt_r, &c, &meta, ams);
			_health_lines(txt_r, &c);
		}
	}
	free(emu.path);
	free(emu.nintendo_path);

	if (!mounted)
		sd_unmount();

	lv_label_set_text(lbl_l, txt_l);
	lv_label_set_text(lbl_r, txt_r);

out:
	free(txt_l);
	free(txt_r);

	return LV_RESULT_OK;
}
