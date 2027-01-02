/*
 * Copyright (c) 2018-2026 CTCaer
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
#include "gui_emmc_tools.h"
#include "gui_tools.h"
#include "fe_emmc_tools.h"
#include "../config.h"
#include "../hos/pkg1.h"
#include "../hos/pkg2.h"
#include "../hos/hos.h"
#include <libs/fatfs/ff.h>

extern char *emmcsn_path_impl(char *path, char *sub_dir, char *filename, sdmmc_storage_t *storage);

typedef struct _emmc_backup_buttons_t
{
	lv_obj_t *emmc_boot;
	lv_obj_t *emmc_raw_gpp;
	lv_obj_t *emmc_sys;
	lv_obj_t *emmc_usr;
	bool raw_emummc;
	bool restore;
} emmc_backup_buttons_t;

static emmc_backup_buttons_t emmc_btn_ctxt;

static void _create_window_backup_restore(emmcPartType_t type, const char* win_label)
{
	emmc_tool_gui_t emmc_tool_gui_ctxt;

	emmc_tool_gui_ctxt.raw_emummc = emmc_btn_ctxt.raw_emummc;

	char win_label_full[80];

	const char *name = win_label + 3;
	while (*name == ' ')
		name++;
	s_printf(win_label_full, "%s%s", emmc_btn_ctxt.restore ? SYMBOL_DOWNLOAD" Restore " : SYMBOL_UPLOAD" Backup ", name);

	lv_obj_t *win = nyx_create_standard_window(win_label_full, NULL);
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

	// Create info elements.
	lv_obj_t *label_info = nyx_label_create(h1, NULL);
	lv_obj_add_style(label_info, &nyx_st.hint, 0);
	lv_obj_set_width(label_info, LV_PCT(100));
	lv_label_set_text_static(label_info, "");
	emmc_tool_gui_ctxt.label_info = label_info;

	lv_obj_set_flex_grow(lv_obj_create(h1), 1);

	emmc_tool_gui_ctxt.bar_teal_bg    = lv_color_hex(0x005A47);
	emmc_tool_gui_ctxt.bar_teal_ind   = lv_color_hex(0x00FFC9);
	emmc_tool_gui_ctxt.bar_orange_bg  = lv_color_hex(0x755000);
	emmc_tool_gui_ctxt.bar_orange_ind = lv_color_hex(0xFFAE00);
	emmc_tool_gui_ctxt.bar_white_bg   = nyx_pal.bar;
	emmc_tool_gui_ctxt.bar_white_ind  = lv_color_hex(0xF0F0F0);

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

	lv_obj_t *label_rate = nyx_label_create(h1, NULL);
	lv_obj_add_style(label_rate, &nyx_st.hint, 0);
	lv_label_set_text_static(label_rate, "");
	lv_obj_set_style_opa(label_rate, LV_OPA_0, 0);
	emmc_tool_gui_ctxt.label_rate = label_rate;

	lv_obj_t *bar_verify = lv_bar_create(h1);
	lv_obj_set_size(bar_verify, LV_PCT(100), LV_DPI / 12);
	lv_bar_set_range(bar_verify, 0, 100);
	nyx_bar_set_colors(bar_verify, emmc_tool_gui_ctxt.bar_teal_bg, emmc_tool_gui_ctxt.bar_teal_ind);
	lv_obj_set_style_opa(bar_verify, LV_OPA_0, 0);
	emmc_tool_gui_ctxt.bar_verify = bar_verify;

	lv_obj_t *label_finish = nyx_label_create(h1, NULL);
	lv_label_set_text_static(label_finish, "");
	emmc_tool_gui_ctxt.label_finish = label_finish;

	// Create log container.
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

	if (!emmc_btn_ctxt.restore)
		dump_emmc_selected(type, &emmc_tool_gui_ctxt);
	else
		restore_emmc_selected(type, &emmc_tool_gui_ctxt);

	nyx_op_cancel_end();
	nyx_window_toggle_buttons(win, false);

	// Refresh AutoRCM button.
	if (emmc_btn_ctxt.restore && (type == PART_BOOT) && !emmc_btn_ctxt.raw_emummc)
	{
		lv_obj_set_checked(autorcm_btn, get_set_autorcm_status(false));
		nyx_generic_onoff_toggle(autorcm_btn);

		if (h_cfg.rcm_patched)
			lv_obj_set_disabled(autorcm_btn, true);
	}
}

static lv_result_t _emmc_backup_buttons_decider(lv_obj_t *btn)
{
	if (!nyx_emmc_check_battery_enough())
		return LV_RESULT_OK;

	char *win_label = lv_label_get_text(nyx_btn_get_label(btn));

	if (emmc_btn_ctxt.emmc_boot == btn)
		_create_window_backup_restore(PART_BOOT, win_label);
	else if (emmc_btn_ctxt.emmc_raw_gpp == btn)
	{
		if (nyx_sd_is_missing())
			return LV_RESULT_OK;
		_create_window_backup_restore(PART_RAW, win_label);
	}
	else if (emmc_btn_ctxt.emmc_sys == btn)
	{
		if (!emmc_btn_ctxt.restore)
			_create_window_backup_restore(PART_SYSTEM, win_label);
		else
			_create_window_backup_restore(PART_GP_ALL, win_label);
	}
	else if (!emmc_btn_ctxt.restore && emmc_btn_ctxt.emmc_usr == btn)
		_create_window_backup_restore(PART_USER, win_label);

	return LV_RESULT_OK;
}

static lv_result_t _emmc_backup_buttons_raw_toggle(lv_obj_t *btn)
{
	nyx_generic_onoff_toggle(btn);

	lv_obj_set_disabled(emmc_btn_ctxt.emmc_boot, false);
	lv_obj_set_disabled(emmc_btn_ctxt.emmc_raw_gpp, false);
	lv_obj_set_disabled(emmc_btn_ctxt.emmc_sys, false);

	// Backup/Restore from and to eMMC.
	if (!lv_obj_is_checked(btn))
	{
		if (!emmc_btn_ctxt.restore)
			lv_label_set_text_static(nyx_btn_get_label(emmc_btn_ctxt.emmc_boot), SYMBOL_UPLOAD"  eMMC BOOT0 & BOOT1");
		else
			lv_label_set_text_static(nyx_btn_get_label(emmc_btn_ctxt.emmc_boot), SYMBOL_DOWNLOAD"  eMMC BOOT0 & BOOT1");

		if (!emmc_btn_ctxt.restore)
			lv_label_set_text_static(nyx_btn_get_label(emmc_btn_ctxt.emmc_raw_gpp), SYMBOL_UPLOAD"  eMMC RAW GPP");
		else
			lv_label_set_text_static(nyx_btn_get_label(emmc_btn_ctxt.emmc_raw_gpp), SYMBOL_DOWNLOAD"  eMMC RAW GPP");

		if (!emmc_btn_ctxt.restore)
			lv_label_set_text_static(nyx_btn_get_label(emmc_btn_ctxt.emmc_sys), SYMBOL_MODULES"  eMMC SYS");
		else
			lv_label_set_text_static(nyx_btn_get_label(emmc_btn_ctxt.emmc_sys), SYMBOL_MODULES"  eMMC ALL");

		if (!emmc_btn_ctxt.restore)
		{
			lv_label_set_text_static(nyx_btn_get_label(emmc_btn_ctxt.emmc_usr), SYMBOL_MODULES_ALT"  eMMC USER");
			lv_obj_set_disabled(emmc_btn_ctxt.emmc_usr, false);
		}

		emmc_btn_ctxt.raw_emummc = false;
	}
	else // Backup/Restore from and to emuMMC.
	{
		if (!emmc_btn_ctxt.restore)
			lv_label_set_text_static(nyx_btn_get_label(emmc_btn_ctxt.emmc_boot), SYMBOL_UPLOAD"  SD emuMMC BOOT0 & BOOT1");
		else
			lv_label_set_text_static(nyx_btn_get_label(emmc_btn_ctxt.emmc_boot), SYMBOL_DOWNLOAD"  SD emuMMC BOOT0 & BOOT1");

		if (!emmc_btn_ctxt.restore)
			lv_label_set_text_static(nyx_btn_get_label(emmc_btn_ctxt.emmc_raw_gpp), SYMBOL_UPLOAD"  SD emuMMC RAW GPP");
		else
			lv_label_set_text_static(nyx_btn_get_label(emmc_btn_ctxt.emmc_raw_gpp), SYMBOL_DOWNLOAD"  SD emuMMC RAW GPP");

		lv_obj_set_disabled(emmc_btn_ctxt.emmc_sys, true);

		if (!emmc_btn_ctxt.restore)
			lv_obj_set_disabled(emmc_btn_ctxt.emmc_usr, true);

		emmc_btn_ctxt.raw_emummc = true;
	}

	return LV_RESULT_OK;
}

lv_result_t create_window_backup_restore_tool(lv_obj_t *btn)
{
	lv_obj_t *win;

	emmc_btn_ctxt.restore = false;
	if (strcmp(lv_label_get_text(nyx_btn_get_label(btn)), SYMBOL_UPLOAD"  Backup eMMC"))
		emmc_btn_ctxt.restore = true;

	if (!emmc_btn_ctxt.restore)
		win = nyx_create_standard_window(SYMBOL_SD" Backup", NULL);
	else
		win = nyx_create_standard_window(SYMBOL_SD" Restore", NULL);

	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_ROW_WRAP);
	lv_obj_set_flex_align(win, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
	lv_obj_set_style_pad_top(win, LV_DPI / 4, 0);
	lv_obj_set_style_pad_row(win, LV_DPI / 3, 0);

	// Create Full container.
	lv_obj_t *h1 = nyx_section_create(win, "Full", (LV_HOR_RES / 9) * 4);

	// Create BOOT0 & BOOT1 button.
	lv_obj_t *btn1 = nyx_btn_create(h1, !emmc_btn_ctxt.restore ? SYMBOL_UPLOAD"  eMMC BOOT0 & BOOT1" : SYMBOL_DOWNLOAD"  eMMC BOOT0 & BOOT1",
		_emmc_backup_buttons_decider);
	emmc_btn_ctxt.emmc_boot = btn1;

	if (!emmc_btn_ctxt.restore)
	{
		nyx_hint_create(h1,
			"Allows you to backup the BOOT physical partitions.\n"
			"They contain the BCT, keys and various package1.\n"
			"#FF8000 These are paired with the RAW GPP backup.#");
	}
	else
	{
		nyx_hint_create(h1,
			"Allows you to restore the BOOT physical partitions.\n"
			"They contain the BCT, keys and various package1.\n"
			"#FF8000 These are paired with the RAW GPP restore.#");
	}

	// Create RAW GPP button.
	lv_obj_t *btn2 = nyx_btn_create(h1, !emmc_btn_ctxt.restore ? SYMBOL_UPLOAD"  eMMC RAW GPP" : SYMBOL_DOWNLOAD"  eMMC RAW GPP",
		_emmc_backup_buttons_decider);
	lv_obj_set_style_margin_top(btn2, LV_DPI / 5, 0);
	emmc_btn_ctxt.emmc_raw_gpp = btn2;

	if (!emmc_btn_ctxt.restore)
	{
		nyx_hint_create(h1,
			"Allows you to backup the GPP physical partition.\n"
			"It contains, CAL0, various package2, SYSTEM, USER, etc.\n"
			"#FF8000 This is paired with the BOOT0/1 backups.#");
	}
	else
	{
		nyx_hint_create(h1,
			"Allows you to restore the GPP physical partition.\n"
			"It contains, CAL0, various package2, SYSTEM, USER, etc.\n"
			"#FF8000 This is paired with the BOOT0/1 restore.#");
	}

	// Create GPP Partitions container.
	lv_obj_t *h2 = nyx_section_create(win, "GPP Partitions", (LV_HOR_RES / 9) * 4);

	// Create SYS/ALL button.
	lv_obj_t *btn3 = nyx_btn_create(h2, !emmc_btn_ctxt.restore ? SYMBOL_MODULES"  eMMC SYS" : SYMBOL_MODULES"  eMMC ALL",
		_emmc_backup_buttons_decider);
	emmc_btn_ctxt.emmc_sys = btn3;

	if (!emmc_btn_ctxt.restore)
	{
		nyx_hint_create(h2,
			"Allows you to backup the partitions from RAW GPP except\n"
			"USER. It contains, CAL0, various package2, SYSTEM, etc.\n"
			"#FF8000 This is an incomplete backup.#");
	}
	else
	{
		nyx_hint_create(h2,
			"Allows you to restore ALL partitions from RAW GPP\n"
			"It contains, CAL0, various package2, SYSTEM, USER, etc.\n");
	}

	// Create USER button.
	if (!emmc_btn_ctxt.restore)
	{
		lv_obj_t *btn4 = nyx_btn_create(h2, SYMBOL_MODULES_ALT"  eMMC USER", _emmc_backup_buttons_decider);
		lv_obj_set_style_margin_top(btn4, LV_DPI / 5, 0);
		emmc_btn_ctxt.emmc_usr = btn4;

		nyx_hint_create(h2,
			"Allows you to backup the USER partition from RAW GPP.\n"
			"#FF8000 This is an incomplete backup.#\n");
	}
	else
	{
		emmc_btn_ctxt.emmc_usr = NULL;
	}

	// Create eMMC/emuMMC On/Off button.
	lv_obj_t *h3 = nyx_section_create(win, NULL, (LV_HOR_RES / 9) * 8 + LV_DPI / 3);
	nyx_line_create(h3, LV_PCT(100), 1);

	lv_obj_t *sd_emummc_raw = lv_button_create(h3);
	nyx_create_onoff_button(h3, sd_emummc_raw, SYMBOL_SD" SD emuMMC Raw Partition", _emmc_backup_buttons_raw_toggle, false);
	lv_obj_set_width(sd_emummc_raw, (LV_HOR_RES / 9) * 4);
	if (sd_is_on_emmc())
		lv_obj_set_disabled(sd_emummc_raw, true);
	emmc_btn_ctxt.raw_emummc = false;

	return LV_RESULT_OK;
}
