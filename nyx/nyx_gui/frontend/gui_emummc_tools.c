/*
 * Copyright (c) 2019-2026 CTCaer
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

#include <stdlib.h>
#include <string.h>

#include <bdk.h>

#include "gui.h"
#include "fe_emummc_tools.h"
#include "gui_tools_partition_manager.h"
#include <libs/fatfs/ff.h>

extern char *emmcsn_path_impl(char *path, char *sub_dir, char *filename, sdmmc_storage_t *storage);

typedef struct _mbr_ctxt_t
{
	u32 available;
	u32 sector[3];
	u32 resized_cnt[3];

	int part_idx;
	u32 sector_start;
} mbr_ctxt_t;

static bool emummc_backup;
static mbr_ctxt_t mbr_ctx;
static lv_obj_t *emummc_manage_window;
static lv_result_t (*emummc_tools)(lv_obj_t *btn);

static lv_result_t _action_emummc_window_close(lv_obj_t *btn)
{
	nyx_win_close_action(btn);

	// Delete and relaunch main emuMMC window.
	nyx_win_close(emummc_manage_window);
	(*emummc_tools)(NULL);

	return LV_RESULT_INVALID;
}

static void _create_window_emummc()
{
	emmc_tool_gui_t emmc_tool_gui_ctxt;

	lv_obj_t *win;
	if (!mbr_ctx.part_idx)
		win = nyx_create_standard_window(SYMBOL_DRIVE" Create SD File emuMMC", _action_emummc_window_close);
	else
		win = nyx_create_standard_window(SYMBOL_DRIVE" Create SD Partition emuMMC", _action_emummc_window_close);
	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_ROW);
	lv_obj_set_style_pad_column(win, LV_DPI / 4, 0);

	//Disable buttons.
	nyx_window_toggle_buttons(win, true);
	nyx_op_cancel_create(win);

	// Create important info container.
	lv_obj_t *h1 = nyx_cont_create(win);
	lv_obj_add_style(h1, &nyx_st.card, 0);
	lv_obj_set_style_bg_color(h1, nyx_pal.bg_dark, 0);
	lv_obj_set_size(h1, (LV_HOR_RES / 9) * 5, LV_PCT(100));
	lv_obj_set_flex_flow(h1, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_style_pad_row(h1, LV_DPI / 10, 0);

	lv_obj_t *label_info = nyx_label_create(h1, NULL);
	lv_obj_add_style(label_info, &nyx_st.hint, 0);
	lv_obj_set_width(label_info, LV_PCT(100));
	lv_label_set_text_static(label_info, "");
	emmc_tool_gui_ctxt.label_info = label_info;

	lv_obj_set_flex_grow(lv_obj_create(h1), 1);

	lv_obj_t *label_pct = nyx_label_create(h1, NULL);
	lv_obj_add_style(label_pct, &nyx_st.title, 0);
	lv_label_set_text_static(label_pct, "0%");
	lv_obj_set_style_opa(label_pct, LV_OPA_0, 0);
	emmc_tool_gui_ctxt.label_pct = label_pct;

	lv_obj_t *bar = lv_bar_create(h1);
	lv_obj_set_size(bar, LV_PCT(100), LV_DPI / 6);
	lv_bar_set_range(bar, 0, 100);
	lv_obj_set_style_opa(bar, LV_OPA_0, 0);
	emmc_tool_gui_ctxt.bar = bar;

	lv_obj_t *label_finish = nyx_label_create(h1, NULL);
	lv_label_set_text_static(label_finish, "");
	emmc_tool_gui_ctxt.label_finish = label_finish;

	lv_obj_t *h2 = lv_obj_create(win);
	lv_obj_add_style(h2, &nyx_st.card, 0);
	lv_obj_set_style_bg_color(h2, nyx_pal.bg_dark, 0);
	lv_obj_set_flex_grow(h2, 1);
	lv_obj_set_height(h2, LV_PCT(100));

	lv_obj_t *label_log = nyx_label_create(h2, NULL);
	lv_obj_add_style(label_log, &nyx_st.mono, 0);
	lv_label_set_long_mode(label_log, LV_LABEL_LONG_MODE_WRAP);
	lv_label_set_text_static(label_log, "");
	lv_obj_set_width(label_log, LV_PCT(100));
	emmc_tool_gui_ctxt.label_log = label_log;

	if (!mbr_ctx.part_idx)
		dump_emummc_file(&emmc_tool_gui_ctxt);
	else
		dump_emummc_raw(&emmc_tool_gui_ctxt, mbr_ctx.part_idx, mbr_ctx.sector_start, mbr_ctx.resized_cnt[mbr_ctx.part_idx - 1]);

	nyx_op_cancel_end();
	nyx_window_toggle_buttons(win, false);
}

static lv_result_t _create_emummc_raw_format(lv_obj_t *mbox, u32 btn_idx)
{
	// Delete parent mbox.
	nyx_mbox_close(mbox);

	// Create partition window.
	if (!btn_idx)
		create_window_sd_partition_manager(NULL);

	mbr_ctx.part_idx = 0;
	mbr_ctx.sector_start = 0;

	return LV_RESULT_INVALID;
}

static lv_result_t _create_emummc_raw_action(lv_obj_t *mbox, u32 btn_idx)
{
	mbr_ctx.sector_start = 0x8000; // Protective offset.

	switch (btn_idx)
	{
	case 0:
		mbr_ctx.part_idx = 1;
		mbr_ctx.sector_start += mbr_ctx.sector[0];
		break;
	case 1:
		mbr_ctx.part_idx = 2;
		mbr_ctx.sector_start += mbr_ctx.sector[1];
		break;
	case 2:
		mbr_ctx.part_idx = 3;
		mbr_ctx.sector_start += mbr_ctx.sector[2];
		break;
	default:
		break;
	}

	nyx_mbox_close(mbox);

	if (btn_idx < 3)
		_create_window_emummc();

	mbr_ctx.part_idx = 0;
	mbr_ctx.sector_start = 0;

	return LV_RESULT_INVALID;
}

static void _create_mbox_emummc_raw()
{
	static const char *mbox_btn_format[] = { "\222Continue", "\222Cancel", "" };
	static char *mbox_btn_parts[] = { "\262Part 1", "\262Part 2", "\262Part 3", "\222Cancel", "" };

	char *txt_buf = malloc(SZ_16K);
	mbr_t *mbr = malloc(sizeof(mbr_t));

	memset(&mbr_ctx, 0, sizeof(mbr_ctxt_t));

	sd_mount();
	sdmmc_storage_read(&sd_storage, 0, 1, mbr);
	sd_unmount();

	emmc_initialize(false);

	u32 emmc_size_safe = emmc_storage.sec_cnt + 0xC000; // eMMC GPP size + BOOT0/1.

	emmc_end();

	for (int i = 1; i < 4; i++)
	{
		u32 part_size = mbr->partitions[i].size_sct;
		u32 part_start = mbr->partitions[i].start_sct;
		u8  part_type = mbr->partitions[i].type;

		// Skip Linux, GPT (Android) and SFD partitions.
		bool valid_part = (part_type != 0x83) && (part_type != 0xEE) && (part_type != 0xFF);

		// Check if at least 4GB and start above 16MB.
		if ((part_size >= 0x80F000) && part_start > 0x8000 && valid_part)
		{
			mbr_ctx.available |= BIT(i - 1);
			mbr_ctx.sector[i - 1] = part_start;

			// Only allow up to 28GB resized emuMMC.
			if (part_size <= 0x3810000)
				mbr_ctx.resized_cnt[i - 1] = part_size - 0xC000; // Save sectors count without protective size and BOOT0/1.
			else if (part_size >= emmc_size_safe)
				mbr_ctx.resized_cnt[i - 1] = 0;
			else
			{
				mbr_ctx.available &= ~BIT(i - 1);
				mbr_ctx.sector[i - 1] = 0;
			}
		}
	}

	if (mbr_ctx.available)
	{
		s_printf(txt_buf,
			"#C7EA46 Found applicable partition(s)!#\n"
			"#FF8000 Choose a partition to continue:#\n\n");
	}
	else
		s_printf(txt_buf, "#FFDD00 Failed to find applicable partition!#\n\n");

	s_printf(txt_buf + strlen(txt_buf),
		"Partition table:\n"
		"#C0C0C0 Part 0: Type: %02x, Start: %08x, Size: %08x#\n"
		"#%s Part 1: Type: %02x, Start: %08x, Size: %08x#\n"
		"#%s Part 2: Type: %02x, Start: %08x, Size: %08x#\n"
		"#%s Part 3: Type: %02x, Start: %08x, Size: %08x#",
		mbr->partitions[0].type, mbr->partitions[0].start_sct, mbr->partitions[0].size_sct,
		(mbr_ctx.available & BIT(0)) ? (mbr_ctx.resized_cnt[0] ? "FFDD00" : "C7EA46") : "C0C0C0",
		 mbr->partitions[1].type, mbr->partitions[1].start_sct, mbr->partitions[1].size_sct,
		(mbr_ctx.available & BIT(1)) ? (mbr_ctx.resized_cnt[1] ? "FFDD00" : "C7EA46") : "C0C0C0",
		 mbr->partitions[2].type, mbr->partitions[2].start_sct, mbr->partitions[2].size_sct,
		(mbr_ctx.available & BIT(2)) ? (mbr_ctx.resized_cnt[2] ? "FFDD00" : "C7EA46") : "C0C0C0",
		 mbr->partitions[3].type, mbr->partitions[3].start_sct, mbr->partitions[3].size_sct);

	if (mbr_ctx.resized_cnt[0] || mbr_ctx.resized_cnt[1] || mbr_ctx.resized_cnt[2])
		strcat(txt_buf, "\n\n#FFDD00 Note:# Yellow entries have USER partition resized.");

	if (!mbr_ctx.available)
		strcat(txt_buf, "\n#FF8000 Do you want to partition the SD card?#\n"
						  "#FF8000 (You will be asked on how to proceed)#");

	lv_obj_t *mbox = nyx_mbox_create(txt_buf, NULL, NULL, LV_HOR_RES / 9 * 6);
	free(txt_buf);
	free(mbr);

	if (mbr_ctx.available)
	{
		// Check available partitions and enable the corresponding buttons.
		mbox_btn_parts[0][0] = (mbr_ctx.available & 1) ? '\222' : '\262';
		mbox_btn_parts[1][0] = (mbr_ctx.available & 2) ? '\222' : '\262';
		mbox_btn_parts[2][0] = (mbr_ctx.available & 4) ? '\222' : '\262';

		nyx_mbox_add_btns(mbox, (const char * const *)mbox_btn_parts, _create_emummc_raw_action);
	}
	else
		nyx_mbox_add_btns(mbox, mbox_btn_format, _create_emummc_raw_format);
}

static lv_result_t _create_emummc_action(lv_obj_t *mbox, u32 btn_idx)
{
	mbr_ctx.part_idx = 0;
	mbr_ctx.sector_start = 0;

	nyx_mbox_close(mbox);

	switch (btn_idx)
	{
	case 0:
		_create_window_emummc();
		break;
	case 1:
		_create_mbox_emummc_raw();
		break;
	}

	return LV_RESULT_INVALID;
}

static lv_result_t _create_mbox_emummc_create(lv_obj_t *btn)
{
	if (!nyx_emmc_check_battery_enough())
		return LV_RESULT_OK;

	static const char * mbox_btn_map[] = { "\222SD File", "\222SD Partition", "\222Cancel", "" };
	nyx_mbox_create(
		"Welcome to #C7EA46 emuMMC# creation tool!\n\n"
		"Please choose what type of emuMMC you want to create.\n"
		"#FF8000 SD File# is saved as files in the FAT partition.\n"
		"#FF8000 SD Partition# is saved as raw image in an available partition.",
		mbox_btn_map, _create_emummc_action, LV_HOR_RES / 9 * 6);

	return LV_RESULT_OK;
}

static void _change_raw_emummc_part_type()
{
	mbr_t *mbr = malloc(sizeof(mbr_t));
	sdmmc_storage_read(&sd_storage, 0, 1, mbr);
	mbr->partitions[mbr_ctx.part_idx].type = 0xE0;
	sdmmc_storage_write(&sd_storage, 0, 1, mbr);
	free(mbr);
}

static lv_result_t _save_emummc_cfg_mig_mbox_action(lv_obj_t *mbox, u32 btn_idx)
{
	// Delete main emuMMC and popup windows and relaunch main emuMMC window.
	nyx_win_close(emummc_manage_window);
	nyx_mbox_close(mbox);

	(*emummc_tools)(NULL);

	return LV_RESULT_INVALID;
}

static void _create_emummc_migrated_mbox()
{
	static const char *mbox_btn_map[] = { "\251", "OK", "\251", "" };
	nyx_mbox_create(
		"#FF8000 emuMMC Configuration#\n\n"
		"#96FF00 The emuMMC configuration#\n#96FF00 was saved to sd card!#",
		mbox_btn_map, _save_emummc_cfg_mig_mbox_action, LV_HOR_RES / 9 * 4);
}

static void _migrate_sd_raw_emummc_based()
{
	char *tmp = malloc(0x80);
	s_printf(tmp, "emuMMC/RAW%d", mbr_ctx.part_idx);

	sd_mount();
	f_mkdir("emuMMC");
	f_mkdir(tmp);
	strcat(tmp, "/raw_based");

	FIL fp;
	if (!f_open(&fp, tmp, FA_CREATE_ALWAYS | FA_WRITE))
	{
		f_write(&fp, &mbr_ctx.sector_start, 4, NULL);
		f_close(&fp);
	}

	s_printf(tmp, "emuMMC/RAW%d", mbr_ctx.part_idx);

	_change_raw_emummc_part_type();

	save_emummc_cfg(mbr_ctx.part_idx, mbr_ctx.sector_start, tmp);
	_create_emummc_migrated_mbox();
	free(tmp);

	sd_unmount();
}

static void _migrate_sd_backup_file_based()
{
	char *emu_path = malloc(128);
	char *parts_path = malloc(128);
	char *backup_path = malloc(128);
	char *backup_file_path = malloc(128);

	sd_mount();
	f_mkdir("emuMMC");

	strcpy(emu_path, "emuMMC/BK");
	u32 base_len = strlen(emu_path);

	for (int j = 0; j < 100; j++)
	{
		update_emummc_base_folder(emu_path, base_len, j);
		if (f_stat(emu_path, NULL) == FR_NO_FILE)
			break;
	}
	base_len = strlen(emu_path);

	f_mkdir(emu_path);
	strcat(emu_path, "/eMMC");
	f_mkdir(emu_path);

	FIL fp;
	// Create file based flag.
	strcpy(emu_path + base_len, "/file_based");
	f_open(&fp, "emuMMC/BK00/file_based", FA_CREATE_ALWAYS | FA_WRITE);
	f_close(&fp);

	if (!emummc_backup)
		emmcsn_path_impl(backup_path, "", "", NULL);
	else
		emmcsn_path_impl(backup_path, "/emummc", "", NULL);

	// Move BOOT0.
	s_printf(backup_file_path, "%s/BOOT0", backup_path);
	strcpy(emu_path + base_len, "/eMMC/BOOT0");
	f_rename(backup_file_path, emu_path);

	// Move BOOT1.
	s_printf(backup_file_path, "%s/BOOT1", backup_path);
	strcpy(emu_path + base_len, "/eMMC/BOOT1");
	f_rename(backup_file_path, emu_path);

	// Move raw GPP.
	bool multipart = false;
	s_printf(backup_file_path, "%s/rawnand.bin", backup_path);

	if (f_stat(backup_file_path, NULL))
		multipart = true;

	if (!multipart)
	{
		strcpy(emu_path + base_len, "/eMMC/00");
		f_rename(backup_file_path, emu_path);
	}
	else
	{
		emu_path[base_len] = 0;
		for (int i = 0; i < 32; i++)
		{
			s_printf(backup_file_path, "%s/rawnand.bin.%02d", backup_path, i);
			s_printf(parts_path, "%s/eMMC/%02d", emu_path, i);
			if (f_rename(backup_file_path, parts_path))
				break;
		}
	}

	free(emu_path);
	free(parts_path);
	free(backup_path);
	free(backup_file_path);

	save_emummc_cfg(0, 0, "emuMMC/BK00");
	_create_emummc_migrated_mbox();
	sd_unmount();
}

static lv_result_t _create_emummc_mig0_action(lv_obj_t *mbox, u32 btn_idx)
{
	nyx_mbox_close(mbox);

	if (!btn_idx)
		_migrate_sd_raw_emummc_based();

	mbr_ctx.part_idx = 0;
	mbr_ctx.sector_start = 0;

	return LV_RESULT_INVALID;
}

static lv_result_t _create_emummc_mig1_action(lv_obj_t *mbox, u32 btn_idx)
{
	nyx_mbox_close(mbox);

	if (!btn_idx)
		_migrate_sd_backup_file_based();

	mbr_ctx.part_idx = 0;
	mbr_ctx.sector_start = 0;

	return LV_RESULT_INVALID;
}

static lv_result_t _create_emummc_migrate_action(lv_obj_t *mbox, u32 btn_idx)
{
	bool backup = false;
	bool emummc = false;

	nyx_mbox_close(mbox);

	switch (btn_idx)
	{
	case 0:
		backup = true;
		break;
	case 1:
		emummc = true;
		break;
	case 2:
		return LV_RESULT_INVALID;
	}

	static const char *mbox_btn_map[] = { "\222Continue", "\222Cancel", "" };
	static const char *mbox_btn_map1[] = { "\251", "OK", "\251", "" };

	if (backup)
	{
		if (!emummc_backup)
			nyx_mbox_create(
				"#C7EA46 Found suitable eMMC backup!#\n\n"
				"#FF8000 Do you want to migrate it?#\n",
				mbox_btn_map, _create_emummc_mig1_action, LV_HOR_RES / 9 * 6);
		else
			nyx_mbox_create(
				"#C7EA46 Found suitable emuMMC backup!#\n\n"
				"#FF8000 Do you want to migrate it?#\n",
				mbox_btn_map, _create_emummc_mig1_action, LV_HOR_RES / 9 * 6);
	}
	else if (emummc)
	{
		nyx_mbox_create(
			"#C7EA46 Found SD Partition based emuMMC!#\n\n"
			"#FF8000 Do you want to repair the config and partition type for it?#\n",
			mbox_btn_map, _create_emummc_mig0_action, LV_HOR_RES / 9 * 6);
	}
	else
		nyx_mbox_create("No emuMMC found!\n", mbox_btn_map1, NULL, LV_HOR_RES / 9 * 6);

	return LV_RESULT_INVALID;
}

typedef struct _emummc_images_t
{
	dirlist_t *dirlist;
	u32 part_sector[3];
	u32 part_type[3];
	u32 part_end[3];
	char part_path[3 * 128];
	lv_obj_t *win;
} emummc_images_t;

static lv_result_t _create_mbox_emummc_migrate(lv_obj_t *btn)
{
	static char *mbox_btn_map[] = { "\262Backup", "\262Fix RAW", "\222Cancel", "" };
	lv_obj_t *mbox = nyx_mbox_create(
		"Welcome to #C7EA46 emuMMC# migration tool!\n\n"
		"Please choose what type of migration you want to do.\n"
		"Anything that was not found will have the button disabled.",
		NULL, NULL, LV_HOR_RES / 9 * 6);

	char *path_buf = malloc(0x512);
	mbr_t *mbr = malloc(sizeof(mbr_t));
	u8 *efi_part = malloc(0x200);

	sd_mount();
	sdmmc_storage_read(&sd_storage, 0, 1, mbr);

	emmc_initialize(false);

	bool backup = false;
	bool emummc = false;
	bool rawnand_backup = false;

	mbr_ctx.sector_start = 0;
	mbr_ctx.part_idx = 0;

	// Try to find a partition based emuMMC.
	for (int i = 1; i < 4; i++)
	{
		mbr_ctx.sector_start = mbr->partitions[i].start_sct;

		if (!mbr_ctx.sector_start)
			continue;

		sdmmc_storage_read(&sd_storage, mbr_ctx.sector_start + 0xC001, 1, efi_part);
		if (!memcmp(efi_part, "EFI PART", 8))
		{
			mbr_ctx.sector_start += 0x8000;
			emummc = true;
			mbr_ctx.part_idx = i;
			break;
		}
		else
		{
			sdmmc_storage_read(&sd_storage, mbr_ctx.sector_start + 0x4001, 1, efi_part);
			if (!memcmp(efi_part, "EFI PART", 8))
			{
				emummc = true;
				mbr_ctx.part_idx = i;
				break;
			}
		}
	}

	emummc_backup = false;

	emmcsn_path_impl(path_buf, "", "BOOT0", &emmc_storage);
	if (!f_stat(path_buf, NULL))
		backup = true;

	emmcsn_path_impl(path_buf, "", "rawnand.bin", &emmc_storage);
	if (!f_stat(path_buf, NULL))
		rawnand_backup = true;

	emmcsn_path_impl(path_buf, "", "rawnand.bin.00", &emmc_storage);
	if (!f_stat(path_buf, NULL))
		rawnand_backup = true;

	backup = backup && rawnand_backup;

	if (!backup)
	{
		rawnand_backup = false;
		emummc_backup = true;

		emmcsn_path_impl(path_buf, "/emummc", "BOOT0", &emmc_storage);
		if (!f_stat(path_buf, NULL))
			backup = true;

		emmcsn_path_impl(path_buf, "/emummc", "rawnand.bin", &emmc_storage);
		if (!f_stat(path_buf, NULL))
			rawnand_backup = true;

		emmcsn_path_impl(path_buf, "/emummc", "rawnand.bin.00", &emmc_storage);
		if (!f_stat(path_buf, NULL))
			rawnand_backup = true;

		backup = backup && rawnand_backup;
	}

	sd_unmount();
	emmc_end();

	// Check available types and enable the corresponding buttons.
	mbox_btn_map[0][0] = backup ? '\222' : '\262';
	mbox_btn_map[1][0] = emummc ? '\222' : '\262';

	free(path_buf);
	free(mbr);
	free(efi_part);

	nyx_mbox_add_btns(mbox, (const char * const *)mbox_btn_map, _create_emummc_migrate_action);

	return LV_RESULT_OK;
}

static emummc_images_t *emummc_img;

static lv_result_t _save_emummc_cfg_mbox_action(lv_obj_t *mbox, u32 btn_idx)
{
	// Free components, delete main emuMMC and popup windows and relaunch main emuMMC window.
	nyx_win_close(emummc_img->win);
	nyx_win_close(emummc_manage_window);
	free(emummc_img->dirlist);
	free(emummc_img);

	nyx_mbox_close(mbox);

	(*emummc_tools)(NULL);

	return LV_RESULT_INVALID;
}

static void _create_emummc_saved_mbox()
{
	static const char *mbox_btn_map[] = { "\251", "OK", "\251", "" };
	nyx_mbox_create(
		"#FF8000 emuMMC Configuration#\n\n"
		"#96FF00 The emuMMC configuration#\n#96FF00 was saved to sd card!#",
		mbox_btn_map, _save_emummc_cfg_mbox_action, LV_HOR_RES / 9 * 4);
}

static lv_result_t _save_raw_emummc_cfg_action(lv_obj_t * btn)
{
	switch (nyx_obj_get_idx(btn))
	{
	case 0:
		save_emummc_cfg(1, emummc_img->part_sector[0], &emummc_img->part_path[0]);
		break;
	case 1:
		save_emummc_cfg(2, emummc_img->part_sector[1], &emummc_img->part_path[128]);
		break;
	case 2:
		save_emummc_cfg(3, emummc_img->part_sector[2], &emummc_img->part_path[256]);
		break;
	}

	_create_emummc_saved_mbox();
	sd_unmount();

	return LV_RESULT_INVALID;
}

static lv_result_t _save_disable_emummc_cfg_action(lv_obj_t * btn)
{
	save_emummc_cfg(0, 0, NULL);
	_create_emummc_saved_mbox();
	sd_unmount();

	return LV_RESULT_INVALID;
}

static lv_result_t _save_file_emummc_cfg_action(lv_obj_t *btn)
{
	save_emummc_cfg(0, 0, nyx_list_get_btn_text(btn));
	_create_emummc_saved_mbox();
	sd_unmount();

	return LV_RESULT_INVALID;
}

static lv_result_t _action_win_change_emummc_close(lv_obj_t *btn)
{
	free(emummc_img->dirlist);
	free(emummc_img);

	return nyx_win_close_action(btn);
}

static lv_result_t _create_change_emummc_window(lv_obj_t *btn_caller)
{
	lv_obj_t *win = nyx_create_standard_window(SYMBOL_SETTINGS" Change emuMMC", _action_win_change_emummc_close);
	nyx_win_add_btn_left(win, SYMBOL_POWER"  Disable", _save_disable_emummc_cfg_action);
	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(win, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
	lv_obj_set_style_pad_top(win, LV_DPI / 4, 0);

	sd_mount();

	emummc_img = malloc(sizeof(emummc_images_t));
	emummc_img->win = win;

	mbr_t *mbr = malloc(sizeof(mbr_t));
	char *path = malloc(512);

	sdmmc_storage_read(&sd_storage, 0, 1, mbr);

	memset(emummc_img->part_path, 0, 3 * 128);

	for (int i = 1; i < 4; i++)
	{
		emummc_img->part_sector[i - 1] = mbr->partitions[i].start_sct;
		emummc_img->part_end[i - 1]    = emummc_img->part_sector[i - 1] + mbr->partitions[i].size_sct - 1;
		emummc_img->part_type[i - 1]   = mbr->partitions[i].type;
	}
	free(mbr);

	emummc_img->dirlist = dirlist("emuMMC", NULL, DIR_SHOW_DIRS);

	if (!emummc_img->dirlist)
		goto out0;

	u32 emummc_idx = 0;

	FIL fp;

	// Check for sd raw partitions, based on the folders in /emuMMC.
	while (emummc_img->dirlist->name[emummc_idx])
	{
		s_printf(path, "emuMMC/%s/raw_based", emummc_img->dirlist->name[emummc_idx]);

		if (!f_stat(path, NULL))
		{
			f_open(&fp, path, FA_READ);
			u32 curr_list_sector = 0;
			f_read(&fp, &curr_list_sector, 4, NULL);
			f_close(&fp);

			// Check if there's a HOS image there.
			if ((curr_list_sector == 2) || (emummc_img->part_sector[0] && curr_list_sector >= emummc_img->part_sector[0] &&
				curr_list_sector < emummc_img->part_end[0] && emummc_img->part_type[0] != 0x83))
			{
				s_printf(&emummc_img->part_path[0], "emuMMC/%s", emummc_img->dirlist->name[emummc_idx]);
				emummc_img->part_sector[0] = curr_list_sector;
				emummc_img->part_end[0]    = 0;
			}
			else if (emummc_img->part_sector[1] && curr_list_sector >= emummc_img->part_sector[1] &&
				curr_list_sector < emummc_img->part_end[1] && emummc_img->part_type[1] != 0x83)
			{
				s_printf(&emummc_img->part_path[1 * 128], "emuMMC/%s", emummc_img->dirlist->name[emummc_idx]);
				emummc_img->part_sector[1] = curr_list_sector;
				emummc_img->part_end[1]    = 0;
			}
			else if (emummc_img->part_sector[2] && curr_list_sector >= emummc_img->part_sector[2] &&
				curr_list_sector < emummc_img->part_end[2] && emummc_img->part_type[2] != 0x83)
			{
				s_printf(&emummc_img->part_path[2 * 128], "emuMMC/%s", emummc_img->dirlist->name[emummc_idx]);
				emummc_img->part_sector[2] = curr_list_sector;
				emummc_img->part_end[2]    = 0;
			}
		}
		emummc_idx++;
	}

	emummc_idx = 0;
	u32 file_based_idx = 0;

	// Sanitize the directory list with sd file based ones.
	while (emummc_img->dirlist->name[emummc_idx])
	{
		s_printf(path, "emuMMC/%s/file_based", emummc_img->dirlist->name[emummc_idx]);

		if (!f_stat(path, NULL))
		{
			char *tmp = emummc_img->dirlist->name[emummc_idx];
			memcpy(emummc_img->dirlist->name[file_based_idx], tmp, strlen(tmp) + 1);
			file_based_idx++;
		}
		emummc_idx++;
	}
	emummc_img->dirlist->name[file_based_idx] = NULL;

out0:;
	// Create SD Raw Partitions container.
	lv_obj_t *h1 = nyx_section_create(win, "SD Raw Partitions", (LV_HOR_RES / 9) * 4);

	char *txt_buf = malloc(SZ_16K);

	// Create RAW buttons.
	for (u32 raw_btn_idx = 0; raw_btn_idx < 3; raw_btn_idx++)
	{
		lv_obj_t *btn = nyx_btn_create(h1, "", _save_raw_emummc_cfg_action);
		lv_obj_set_width(btn, LV_DPI * 3);
		nyx_obj_set_idx(btn, raw_btn_idx);
		if (raw_btn_idx)
			lv_obj_set_style_margin_top(btn, LV_DPI / 5, 0);

		lv_obj_t *btn_label = nyx_btn_get_label(btn);

		if (emummc_img->part_type[raw_btn_idx] != 0x83)
		{
			s_printf(txt_buf, "SD RAW %d", raw_btn_idx + 1);
			lv_label_set_text(btn_label, txt_buf);
		}

		if (!emummc_img->part_sector[raw_btn_idx] || emummc_img->part_type[raw_btn_idx] == 0x83 || !emummc_img->part_path[raw_btn_idx * 128])
		{
			lv_obj_set_disabled(btn, true);

			if (emummc_img->part_type[raw_btn_idx] == 0x83)
				lv_label_set_text_static(btn_label, "Linux");
		}

		s_printf(txt_buf, "Sector start: 0x%08X\nFolder: %s", emummc_img->part_sector[raw_btn_idx], &emummc_img->part_path[raw_btn_idx * 128]);
		nyx_hint_create(h1, txt_buf);
	}
	free(txt_buf);

	// Create SD File Based container.
	lv_obj_t *h2 = nyx_section_create(win, "SD File Based", (LV_HOR_RES / 9) * 4);

	lv_obj_t *list_sd_based = nyx_list_create(h2);
	lv_obj_set_size(list_sd_based, LV_PCT(100), LV_VER_RES * 6 / 10);

	if (!emummc_img->dirlist)
		goto out1;

	emummc_idx = 0;

	// Add file based to the list.
	while (emummc_img->dirlist->name[emummc_idx])
	{
		s_printf(path, "emuMMC/%s", emummc_img->dirlist->name[emummc_idx]);

		nyx_list_add(list_sd_based, NULL, path, _save_file_emummc_cfg_action);

		emummc_idx++;
	}

out1:
	if (!lv_obj_get_child_count(list_sd_based))
	{
		lv_obj_set_flex_align(list_sd_based, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
		lv_obj_t *lbl_empty = nyx_hint_create(list_sd_based, "No file based emuMMC found in #C7EA46 emuMMC/#");
		lv_obj_set_style_text_align(lbl_empty, LV_TEXT_ALIGN_CENTER, 0);
	}

	free(path);
	sd_unmount();

	return LV_RESULT_OK;
}

lv_result_t create_win_emummc_tools(lv_obj_t *btn)
{
	if (nyx_sd_is_missing())
		return LV_RESULT_OK;

	lv_obj_t *win = nyx_create_standard_window(SYMBOL_EDIT" emuMMC Manage", NULL);
	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(win, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
	lv_obj_set_style_pad_top(win, LV_DPI / 4, 0);

	// Set resources to be managed by other windows.
	emummc_manage_window = win;
	emummc_tools = create_win_emummc_tools;

	sd_mount();

	emummc_cfg_t emu_info;
	load_emummc_cfg(&emu_info);

	sd_unmount();

	// Create emuMMC Info & Selection container.
	lv_obj_t *h1 = nyx_section_create(win, "emuMMC Info & Selection", (LV_HOR_RES / 9) * 4);

	// Create emuMMC info labels.
	nyx_label_create(h1, emu_info.enabled ? "#96FF00 "SYMBOL_OK"  Enabled!#" : "#FF8000 "SYMBOL_CLOSE"  Disabled!#");

	char *txt_buf = malloc(SZ_16K);

	if (emu_info.enabled)
	{
		if (emu_info.sector)
			s_printf(txt_buf, "#00DDFF Type:# SD Raw Partition\n#00DDFF Sector:# 0x%08X\n#00DDFF Nintendo folder:# %s\n",
				emu_info.sector, emu_info.nintendo_path ? emu_info.nintendo_path : "");
		else
			s_printf(txt_buf, "#00DDFF Type:# SD File\n#00DDFF Base folder:# %s\n#00DDFF Nintendo folder:# %s\n",
				emu_info.path ? emu_info.path : "", emu_info.nintendo_path ? emu_info.nintendo_path : "");
	}
	else
		strcpy(txt_buf, "emuMMC is disabled and eMMC will be used for boot.\n\n\n");

	nyx_hint_create(h1, txt_buf);

	if (emu_info.path)
		free(emu_info.path);
	if (emu_info.nintendo_path)
		free(emu_info.nintendo_path);
	free(txt_buf);

	// Create Change emuMMC button.
	lv_obj_t *btn2 = nyx_btn_create(h1, SYMBOL_SETTINGS"  Change emuMMC", _create_change_emummc_window);
	lv_obj_set_style_margin_top(btn2, LV_DPI / 5, 0);

	nyx_hint_create(h1,
		"Choose between images created in the emuMMC folder\n"
		"or in SD card partitions. You can have at most 3 partition\n"
		"based and countless file based.");

	// Create emuMMC Tools container.
	lv_obj_t *h2 = nyx_section_create(win, "emuMMC Tools", (LV_HOR_RES / 9) * 4);

	// Create Create emuMMC button.
	nyx_btn_create(h2, SYMBOL_DRIVE"  Create emuMMC", _create_mbox_emummc_create);

	nyx_hint_create(h2,
		"Allows you to create a new #C7EA46 SD File# or #C7EA46 SD Raw Partition#\n"
		"emuMMC. You can create it from eMMC or a eMMC Backup.\n");

	// Create Migrate emuMMC button.
	lv_obj_t *btn4 = nyx_btn_create(h2, SYMBOL_SHUFFLE"  Migrate emuMMC", _create_mbox_emummc_migrate);
	lv_obj_set_style_margin_top(btn4, LV_DPI / 5, 0);

	nyx_hint_create(h2,
		"Migrate a backup to a #C7EA46 SD File emuMMC# or repair an existing\n#C7EA46 SD Raw Partition emuMMC#.\n");

	return LV_RESULT_OK;
}
