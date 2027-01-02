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
#include "gui_tools.h"
#include "gui_info.h"
#include "gui_bt.h"
#include "gui_dock.h"
#include "gui_entries.h"
#include "gui_files.h"
#include "../config.h"
#include <libs/lvgl/lvgl.h>

#define CLOCK_MIN_YEAR 2025
#define CLOCK_MAX_YEAR (CLOCK_MIN_YEAR + 10)
#define CLOCK_YEARLIST "2025\n2026\n2027\n2028\n2029\n2030\n2031\n2032\n2033\n2034\n2035"

static lv_obj_t *autoboot_btn;
static bool autoboot_first_time = true;

static bool ini_changes_made = false;
static bool nyx_changes_made = false;

static lv_result_t auto_hos_poweroff_toggle(lv_obj_t *btn)
{
	h_cfg.autohosoff = !h_cfg.autohosoff;
	ini_changes_made = true;

	if (!h_cfg.autohosoff)
		lv_obj_set_checked(btn, false);
	else
		lv_obj_set_checked(btn, true);

	nyx_generic_onoff_toggle(btn);

	return LV_RESULT_OK;
}

static lv_result_t auto_nogc_toggle(lv_obj_t *btn)
{
	h_cfg.autonogc = !h_cfg.autonogc;
	ini_changes_made = true;

	if (!h_cfg.autonogc)
		lv_obj_set_checked(btn, false);
	else
		lv_obj_set_checked(btn, true);

	nyx_generic_onoff_toggle(btn);

	return LV_RESULT_OK;
}

static lv_result_t _update_r2p_action(lv_obj_t *btn)
{
	h_cfg.updater2p = !h_cfg.updater2p;
	ini_changes_made = true;

	if (!h_cfg.updater2p)
		lv_obj_set_checked(btn, false);
	else
		lv_obj_set_checked(btn, true);

	nyx_generic_onoff_toggle(btn);

	return LV_RESULT_OK;
}

static void _autoboot_btn_refresh()
{
	lv_obj_set_checked(autoboot_btn, h_cfg.autoboot != 0);
	nyx_generic_onoff_toggle(autoboot_btn);
}

static lv_result_t _win_autoboot_close_action(lv_obj_t * btn)
{
	_autoboot_btn_refresh();

	return nyx_win_close_action(btn);
}

static lv_result_t _autoboot_disable_action(lv_obj_t *btn)
{
	h_cfg.autoboot = 0;
	h_cfg.autoboot_list = 0;
	ini_changes_made = true;

	_autoboot_btn_refresh();

	return nyx_win_close_action(btn);
}

#define BOOT_ONCE_PATH "bootloader/enodia/bootonce"

static bool boot_once;

static lv_result_t _boot_once_toggle(lv_obj_t *btn)
{
	boot_once = lv_obj_is_checked(btn);

	return nyx_generic_onoff_toggle(btn);
}

static lv_result_t _boot_once_set(lv_obj_t *btn, bool list)
{
	char buf[16];
	s_printf(buf, "%d %d\n", lv_obj_get_index(btn) + 1, list);

	sd_mount();
	f_mkdir("bootloader/enodia");
	int res = sd_save_to_file(buf, strlen(buf), BOOT_ONCE_PATH);
	sd_unmount();

	nyx_toast(res ? "Failed to save" : "Boots on the next start only");
	_autoboot_btn_refresh();

	return nyx_win_close_action(btn);
}

static lv_result_t _autoboot_enable_main_action(lv_obj_t *btn)
{
	if (boot_once)
		return _boot_once_set(btn, false);

	h_cfg.autoboot = lv_obj_get_index(btn) + 1;
	h_cfg.autoboot_list = 0;
	ini_changes_made = true;

	_autoboot_btn_refresh();

	return nyx_win_close_action(btn);
}

static lv_result_t _autoboot_enable_more_action(lv_obj_t *btn)
{
	if (boot_once)
		return _boot_once_set(btn, true);

	h_cfg.autoboot = lv_obj_get_index(btn) + 1;
	h_cfg.autoboot_list = 1;
	ini_changes_made = true;

	_autoboot_btn_refresh();

	return nyx_win_close_action(btn);
}

static void _create_autoboot_window()
{
	lv_obj_t *win = nyx_create_standard_window(SYMBOL_GPS" Auto Boot", _win_autoboot_close_action);
	nyx_win_add_btn_left(win, SYMBOL_POWER" Disable", _autoboot_disable_action);
	nyx_win_add_toggle_left(win, SYMBOL_REFRESH" Boot Once", _boot_once_toggle);
	boot_once = false;
	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(win, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
	lv_obj_set_style_pad_top(win, LV_DPI / 4, 0);

	// Main configurations container.
	lv_obj_t *h1 = nyx_section_create(win, "Main configurations", (LV_HOR_RES / 9) * 4);

	// Create list and populate it with Main boot entries.
	lv_obj_t *list_main = nyx_list_create(h1);
	lv_obj_set_size(list_main, LV_PCT(100), LV_VER_RES * 4 / 7);

	sd_mount();

	// Parse hekate main configuration.
	LIST_INIT(ini_sections);
	if (!ini_parse(&ini_sections, "bootloader/hekate_ipl.ini", false))
	{
		LIST_FOREACH_ENTRY(ini_sec_t, ini_sec, &ini_sections, link)
		{
			if (!strcmp(ini_sec->name, "config") || (ini_sec->type != INI_CHOICE))
				continue;

			nyx_list_add(list_main, NULL, ini_sec->name, _autoboot_enable_main_action);
		}

		ini_free(&ini_sections);
	}

	// More configuration container.
	lv_obj_t *h2 = nyx_section_create(win, "Ini folder configurations", (LV_HOR_RES / 9) * 4);

	// Create list and populate it with more cfg boot entries.
	lv_obj_t *list_more_cfg = nyx_list_create(h2);
	lv_obj_set_size(list_more_cfg, LV_PCT(100), LV_VER_RES * 4 / 7);

	// Parse all .ini files in ini folder.
	LIST_INIT(ini_list_sections);
	if (!ini_parse(&ini_list_sections, "bootloader/ini", true))
	{
		LIST_FOREACH_ENTRY(ini_sec_t, ini_sec, &ini_list_sections, link)
		{
			if (!strcmp(ini_sec->name, "config") || (ini_sec->type != INI_CHOICE))
				continue;

			nyx_list_add(list_more_cfg, NULL, ini_sec->name, _autoboot_enable_more_action);
		}

		ini_free(&ini_list_sections);
	}

	sd_unmount();
}

static lv_result_t _autoboot_hide_delay_action(lv_obj_t *btn)
{
	if (!autoboot_first_time)
		_create_autoboot_window();

	if (!h_cfg.autoboot && autoboot_first_time)
		lv_obj_set_checked(btn, false);
	else
		lv_obj_set_checked(btn, true);
	autoboot_first_time = false;

	nyx_generic_onoff_toggle(btn);

	return LV_RESULT_INVALID;
}

static lv_result_t _autoboot_delay_action(lv_obj_t *ddlist)
{
	u32 new_selection = lv_dropdown_get_selected(ddlist);
	if (h_cfg.bootwait != new_selection)
	{
		h_cfg.bootwait = new_selection;
		ini_changes_made = true;
	}

	return LV_RESULT_OK;
}

static lv_result_t _slider_brightness_action(lv_obj_t * slider)
{
	display_backlight_brightness(lv_slider_get_value(slider) - 20, 0);
	h_cfg.backlight = lv_slider_get_value(slider);
	ini_changes_made = true;

	return LV_RESULT_OK;
}

static lv_result_t _data_verification_action(lv_obj_t *ddlist)
{
	u32 new_selection = lv_dropdown_get_selected(ddlist);
	if (n_cfg.verification != new_selection)
	{
		n_cfg.verification = new_selection;
		nyx_changes_made = true;
	}

	return LV_RESULT_OK;
}

static lv_result_t _boot_last_action(lv_obj_t *btn)
{
	n_cfg.boot_last = !n_cfg.boot_last;
	nyx_changes_made = true;

	lv_obj_set_checked(btn, n_cfg.boot_last);
	nyx_generic_onoff_toggle(btn);

	return LV_RESULT_OK;
}

static lv_result_t _launch_list_action(lv_obj_t *btn)
{
	n_cfg.launch_list = !n_cfg.launch_list;
	nyx_changes_made = true;

	if (!n_cfg.launch_list)
		lv_obj_set_checked(btn, false);
	else
		lv_obj_set_checked(btn, true);

	nyx_generic_onoff_toggle(btn);

	return LV_RESULT_OK;
}

static lv_result_t _bluetooth_action(lv_obj_t *btn)
{
	nyx_changes_made = true;
	nyx_bt_set_enabled(!n_cfg.bt_enable);

	if (!n_cfg.bt_enable)
		lv_obj_set_checked(btn, false);
	else
		lv_obj_set_checked(btn, true);

	nyx_generic_onoff_toggle(btn);

	return LV_RESULT_OK;
}

static lv_result_t _usb_ctrl_action(lv_obj_t *btn)
{
	n_cfg.usb_ctrl = !n_cfg.usb_ctrl;
	nyx_changes_made = true;

	if (!n_cfg.usb_ctrl)
		lv_obj_set_checked(btn, false);
	else
		lv_obj_set_checked(btn, true);

	nyx_generic_onoff_toggle(btn);

	if (n_cfg.usb_ctrl)
		nyx_usb_ctrl_start();
	else
		nyx_usb_ctrl_stop();

	return LV_RESULT_OK;
}

static lv_result_t _entries_columns_action(lv_obj_t *btn)
{
	n_cfg.entries_5_col = !n_cfg.entries_5_col;
	nyx_changes_made = true;

	if (!n_cfg.entries_5_col)
		lv_obj_set_checked(btn, false);
	else
		lv_obj_set_checked(btn, true);

	nyx_generic_onoff_toggle(btn);

	return LV_RESULT_OK;
}

static void _create_color_button(lv_obj_t *btn, u16 hue, nyx_action_t action)
{
	lv_color_t color = hue ? lv_color_hsv_to_rgb(hue, 100, 100) : lv_color_hsv_to_rgb(53, 8, 90);

	lv_obj_set_size(btn, LV_DPI * 7 / 11, LV_DPI * 7 / 11);
	lv_obj_set_style_radius(btn, 0, 0);
	lv_obj_set_style_bg_color(btn, color, 0);
	lv_obj_set_style_bg_color(btn, color, LV_STATE_PRESSED);
	lv_obj_set_style_border_color(btn, lv_color_white(), LV_STATE_PRESSED);
	lv_obj_set_style_border_opa(btn, LV_OPA_50, LV_STATE_PRESSED);
	lv_obj_set_style_border_width(btn, 4, LV_STATE_PRESSED);
	if (hue == 167)
	{
		lv_obj_set_style_border_color(btn, lv_color_black(), 0);
		lv_obj_set_style_border_opa(btn, LV_OPA_20, 0);
		lv_obj_set_style_border_width(btn, 3, 0);
	}

	nyx_obj_set_idx(btn, hue);
	nyx_obj_set_action(btn, action);
}

typedef struct _color_test_ctxt
{
	u32 bg;
	u16 hue;
	u8 r;
	u8 g;
	u8 b;

	lv_obj_t *window;
	lv_obj_t *label;
	lv_obj_t *icons;
	lv_obj_t *slider;
	lv_obj_t *button;
	lv_obj_t *hue_slider;
	lv_obj_t *hue_label;

	lv_obj_t *r_slider;
	lv_obj_t *r_label;
	lv_obj_t *g_slider;
	lv_obj_t *g_label;
	lv_obj_t *b_slider;
	lv_obj_t *b_label;

	lv_obj_t *box;

	lv_obj_t *btn_reset;
	lv_obj_t *btn_apply;
	lv_obj_t *btn_black;
	lv_obj_t *corner_btns[3];
	u32 corners;
} color_test_ctxt;

color_test_ctxt color_test;

static lv_result_t _action_win_nyx_colors_save(lv_obj_t *btn)
{
	n_cfg.theme_bg    = color_test.bg;
	n_cfg.theme_color = color_test.hue;
	n_cfg.corners     = color_test.corners;

	// Save nyx config.
	create_nyx_config_entry(true);

	reload_nyx(NULL, false);

	return LV_RESULT_OK;
}

static void _show_new_nyx_color(bool update_bg)
{
	u32 bg = color_test.bg;
	u16 hue = color_test.hue;

	lv_color_t bgc       = lv_color_hex(bg);                              // COLOR_HOS_BG.
	lv_color_t bgc_light = lv_color_hex(bg ? (bg + 0x101010) : 0x2D2D2D); // COLOR_HOS_BG_LIGHT.
	lv_color_t bgc_press = lv_color_hex(bg ? (bg + 0x232323) : 0x404040); // 0x505050.
	lv_color_t bg_border = lv_color_hex(bg ? (bg + 0x202020) : 0x3D3D3D); // COLOR_HOS_BG_LIGHTER.
	lv_color_t color     = hue ? lv_color_hsv_to_rgb(hue, 100, 100) : lv_color_hsv_to_rgb(53, 8, 90);

	lv_obj_t *sliders[] = { color_test.hue_slider, color_test.slider, color_test.r_slider, color_test.g_slider, color_test.b_slider };

	if (update_bg)
	{
		lv_obj_t *win = nyx_win_from_obj(color_test.window);
		lv_obj_set_style_bg_color(win, bgc, 0);
		lv_obj_set_style_bg_color(nyx_win_get_header(win), bgc, 0);
		lv_obj_set_style_bg_color(nyx_win_get_footer(win), bgc, 0);

		lv_obj_t *btns[] = { color_test.btn_reset, color_test.btn_apply, color_test.btn_black };
		for (u32 i = 0; i < ARRAY_SIZE(btns); i++)
		{
			lv_obj_set_style_bg_color(btns[i], bgc_light, 0);
			lv_obj_set_style_bg_color(btns[i], bgc_press, LV_STATE_PRESSED);
		}

		for (u32 i = 0; i < ARRAY_SIZE(sliders); i++)
			lv_obj_set_style_bg_color(sliders[i], bg_border, LV_PART_MAIN);
	}
	else
	{
		lv_obj_set_style_text_color(color_test.label, color, 0);
		lv_obj_set_style_text_color(color_test.icons, color, 0);

		lv_color_t ind = hue ? lv_color_hsv_to_rgb(hue, 100, 72) : lv_color_hsv_to_rgb(53, 8, 65);
		for (u32 i = 0; i < ARRAY_SIZE(sliders); i++)
		{
			lv_obj_set_style_bg_color(sliders[i], color, LV_PART_KNOB);
			lv_obj_set_style_bg_color(sliders[i], ind, LV_PART_INDICATOR);
		}
	}

	lv_obj_set_style_bg_color(color_test.button, bgc_press, LV_STATE_CHECKED);
	lv_obj_set_style_border_color(color_test.button, color, LV_STATE_CHECKED);
	lv_obj_set_style_border_width(color_test.button, 2, LV_STATE_CHECKED);
	lv_obj_set_style_text_color(color_test.button, color, LV_STATE_CHECKED);
}

static void _set_value_label(lv_obj_t *label, u32 value)
{
	char txt[8];
	s_printf(txt, "%03d", value);
	lv_label_set_text(label, txt);
}

static void _update_bg_box()
{
	lv_obj_set_style_bg_color(color_test.box, lv_color_hex((color_test.r << 16) | (color_test.g << 8) | color_test.b), 0);
}

static lv_result_t _slider_hue_action(lv_obj_t *slider)
{
	if (color_test.hue != lv_slider_get_value(slider))
	{
		color_test.hue = lv_slider_get_value(slider);

		_show_new_nyx_color(false);
		_set_value_label(color_test.hue_label, color_test.hue);
	}

	return LV_RESULT_OK;
}

static lv_result_t _slider_rgb_action(lv_obj_t *slider)
{
	u8 value = lv_slider_get_value(slider);

	if (slider == color_test.r_slider)
	{
		color_test.r = value;
		_set_value_label(color_test.r_label, value);
	}
	else if (slider == color_test.g_slider)
	{
		color_test.g = value;
		_set_value_label(color_test.g_label, value);
	}
	else
	{
		color_test.b = value;
		_set_value_label(color_test.b_label, value);
	}

	_update_bg_box();

	return LV_RESULT_OK;
}

static lv_result_t _preset_bg_apply(lv_obj_t *btn)
{
	color_test.bg = (color_test.r << 16) | (color_test.g << 8) | color_test.b;

	_show_new_nyx_color(true);

	return LV_RESULT_OK;
}

static lv_result_t _preset_bg_black(lv_obj_t *btn)
{
	color_test.bg = 0;

	_show_new_nyx_color(true);

	return LV_RESULT_OK;
}

static lv_result_t _preset_bg_reset(lv_obj_t *btn)
{
	color_test.r = 0x2D;
	color_test.g = 0x2D;
	color_test.b = 0x2D;
	color_test.bg = 0x2D2D2D;

	_update_bg_box();

	lv_slider_set_value(color_test.r_slider, color_test.r, LV_ANIM_OFF);
	lv_slider_set_value(color_test.g_slider, color_test.g, LV_ANIM_OFF);
	lv_slider_set_value(color_test.b_slider, color_test.b, LV_ANIM_OFF);

	_set_value_label(color_test.r_label, color_test.r);
	_set_value_label(color_test.g_label, color_test.g);
	_set_value_label(color_test.b_label, color_test.b);

	_show_new_nyx_color(true);

	return LV_RESULT_OK;
}

static lv_result_t _preset_hue_action(lv_obj_t *btn)
{
	u32 hue = nyx_obj_get_idx(btn);

	if (color_test.hue != hue)
	{
		color_test.hue = hue;

		_set_value_label(color_test.hue_label, color_test.hue);
		lv_slider_set_value(color_test.hue_slider, color_test.hue, LV_ANIM_OFF);

		_show_new_nyx_color(false);
	}

	return LV_RESULT_OK;
}

static void _show_corners()
{
	static const int32_t radius[] = { 10, 4, 0 };
	static const int32_t box_radius[] = { 8, 4, 0 };

	for (u32 i = 0; i < ARRAY_SIZE(color_test.corner_btns); i++)
	{
		lv_obj_set_checked(color_test.corner_btns[i], i == color_test.corners);
		lv_obj_set_style_radius(color_test.corner_btns[i], radius[color_test.corners], 0);
	}
	lv_obj_set_style_radius(color_test.button, radius[color_test.corners], 0);
	lv_obj_set_style_radius(color_test.box, box_radius[color_test.corners], 0);
}

static lv_result_t _corners_action(lv_obj_t *btn)
{
	color_test.corners = nyx_obj_get_idx(btn);
	_show_corners();

	return LV_RESULT_OK;
}

static const u16 theme_colors[18] = {
	0, 4, 13, 23, 33, 43, 54, 66, 89, 124, 167, 187, 200, 208, 231, 261, 291, 341
};

static lv_result_t _action_win_nyx_colors_close(lv_obj_t * btn)
{
	return nyx_win_close_action(btn);
}

static lv_obj_t *_create_row(lv_obj_t *parent)
{
	lv_obj_t *row = nyx_cont_create(parent);
	lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
	lv_obj_set_style_pad_column(row, LV_DPI / 4, 0);

	return row;
}

static lv_obj_t *_create_color_slider(lv_obj_t *parent, int32_t width, int32_t min, int32_t max, int32_t value,
	nyx_action_t action, lv_obj_t **label)
{
	lv_obj_t *row = _create_row(parent);
	lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

	lv_obj_t *slider = lv_slider_create(row);
	lv_obj_set_size(slider, width, LV_DPI * 2 / 10);
	lv_slider_set_range(slider, min, max);
	lv_slider_set_value(slider, value, LV_ANIM_OFF);
	nyx_obj_set_change_action(slider, action);

	*label = nyx_label_create(row, NULL);
	_set_value_label(*label, value);

	return slider;
}

#define WALL_DIR      "bootloader/res"
#define WALL_DEFAULT  "bootloader/res/background.bmp"
#define WALL_MAX      64

static char *wall_paths;
static u32 wall_count;
static char wall_pick[128];

static void _wallpaper_apply(const char *value)
{
	strcpy(n_cfg.wallpaper, value);
	create_nyx_config_entry(true);
	reload_nyx(NULL, false);
}

static lv_result_t _wallpaper_use_action(lv_obj_t *btn)
{
	_wallpaper_apply(!strcmp(wall_pick, WALL_DEFAULT) ? "" : wall_pick);

	return LV_RESULT_OK;
}

static lv_result_t _wallpaper_item_action(lv_obj_t *btn)
{
	u32 idx = nyx_obj_get_idx(btn);
	if (!idx)
	{
		_wallpaper_apply("none");
		return LV_RESULT_OK;
	}

	if (idx > wall_count)
		return LV_RESULT_OK;

	strcpy(wall_pick, wall_paths + (idx - 1) * 128);
	nyx_view_image(wall_pick, SYMBOL_OK" Use", _wallpaper_use_action);

	return LV_RESULT_OK;
}

static lv_result_t _wallpaper_close_action(lv_obj_t *btn)
{
	free(wall_paths);
	wall_paths = NULL;
	wall_count = 0;

	return nyx_win_close_action(btn);
}

static lv_result_t _create_window_wallpaper(lv_obj_t *btn)
{
	lv_obj_t *win = nyx_create_standard_window(SYMBOL_CAMERA" Wallpaper", _wallpaper_close_action);
	lv_obj_t *list = nyx_list_create(win);
	lv_obj_set_size(list, LV_PCT(100), LV_PCT(100));

	wall_paths = zalloc(WALL_MAX * 128);
	wall_count = 0;

	bool none = !hekate_bg;
	lv_obj_t *row = nyx_list_add(list, SYMBOL_CLOSE, "None", _wallpaper_item_action);
	nyx_obj_set_idx(row, 0);
	if (none)
		lv_obj_set_checked(row, true);

	sd_mount();

	DIR dir;
	FILINFO fno;
	if (!f_opendir(&dir, WALL_DIR))
	{
		while (wall_count < WALL_MAX && !f_readdir(&dir, &fno) && fno.fname[0])
		{
			if (fno.fattrib & AM_DIR)
				continue;

			const char *dot = strrchr(fno.fname, '.');
			if (!dot || strcasecmp(dot, ".bmp") || strlen(fno.fname) > 100)
				continue;

			char *path = wall_paths + wall_count * 128;
			s_printf(path, WALL_DIR"/%s", fno.fname);

			u32 w, h;
			if (!nyx_bmp_size(path, &w, &h) || w != 1280 || h != 720)
				continue;

			wall_count++;
			row = nyx_list_add(list, SYMBOL_CAMERA, fno.fname, _wallpaper_item_action);
			lv_label_set_recolor(lv_obj_get_child(row, -1), false);
			nyx_obj_set_idx(row, wall_count);

			bool current = n_cfg.wallpaper[0] ? !strcmp(path, n_cfg.wallpaper) : !strcmp(path, WALL_DEFAULT);
			if (!none && current)
				lv_obj_set_checked(row, true);
		}
		f_closedir(&dir);
	}

	sd_unmount();

	if (!wall_count)
		nyx_list_add(list, NULL, "#FFDD00 Put 1280x720 32-bit BMPs in "WALL_DIR".#", NULL);

	return LV_RESULT_OK;
}

static lv_result_t _create_window_nyx_colors(lv_obj_t *btn)
{
	lv_obj_t *win = nyx_create_standard_window(SYMBOL_COPY" Nyx Color Theme", _action_win_nyx_colors_close);
	nyx_btn_set_primary(nyx_win_add_btn(win, SYMBOL_SAVE" Save & Reload", _action_win_nyx_colors_save));
	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_style_pad_row(win, LV_DPI / 7, 0);
	color_test.window = win;

	// Set current theme colors.
	color_test.bg  = n_cfg.theme_bg;
	color_test.hue = n_cfg.theme_color;
	color_test.corners = n_cfg.corners;
	u32 bg = n_cfg.theme_bg ? n_cfg.theme_bg : 0x2D2D2D;
	color_test.r = (bg >> 16) & 0xFF;
	color_test.g = (bg >>  8) & 0xFF;
	color_test.b = (bg >>  0) & 0xFF;

	nyx_label_create(win, "Accent color:");

	// Create color preset buttons.
	lv_obj_t *presets = _create_row(win);
	lv_obj_set_style_pad_column(presets, 0, 0);
	for (u32 i = 0; i < ARRAY_SIZE(theme_colors); i++)
		_create_color_button(lv_button_create(presets), theme_colors[i], _preset_hue_action);

	color_test.hue_slider = _create_color_slider(win, LV_DPI * 213 / 20, 0, 359, color_test.hue, _slider_hue_action, &color_test.hue_label);

	nyx_label_create(win, "Theme color:");

	lv_obj_t *row = _create_row(win);

	lv_obj_t *rgb = nyx_cont_create(row);
	lv_obj_set_flex_flow(rgb, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_style_pad_row(rgb, LV_DPI / 7, 0);
	color_test.r_slider = _create_color_slider(rgb, LV_DPI * 85 / 16, 11, 100, color_test.r, _slider_rgb_action, &color_test.r_label);
	color_test.g_slider = _create_color_slider(rgb, LV_DPI * 85 / 16, 11, 100, color_test.g, _slider_rgb_action, &color_test.g_label);
	color_test.b_slider = _create_color_slider(rgb, LV_DPI * 85 / 16, 11, 100, color_test.b, _slider_rgb_action, &color_test.b_label);

	// Create theme color box.
	lv_obj_t *bg_box = lv_obj_create(row);
	lv_obj_set_size(bg_box, LV_DPI * 10 / 7, LV_DPI * 18 / 13);
	lv_obj_set_style_bg_opa(bg_box, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(bg_box, 8, 0);
	lv_obj_set_style_border_color(bg_box, lv_color_white(), 0);
	lv_obj_set_style_border_opa(bg_box, LV_OPA_20, 0);
	lv_obj_set_style_border_width(bg_box, 2, 0);
	color_test.box = bg_box;
	_update_bg_box();

	// Create theme color buttons.
	lv_obj_t *btns = nyx_cont_create(row);
	lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW_WRAP);
	lv_obj_set_width(btns, LV_DPI * 10 / 3 + LV_DPI / 5);
	lv_obj_set_style_pad_gap(btns, LV_DPI / 7, 0);

	color_test.btn_reset = nyx_btn_create(btns, SYMBOL_REFRESH" Grey", _preset_bg_reset);
	lv_obj_set_width(color_test.btn_reset, LV_DPI * 5 / 3);
	color_test.btn_black = nyx_btn_create(btns, SYMBOL_BRIGHTNESS" Black", _preset_bg_black);
	lv_obj_set_width(color_test.btn_black, LV_DPI * 5 / 3);
	color_test.btn_apply = nyx_btn_create(btns, SYMBOL_LIST" Custom Color", _preset_bg_apply);
	lv_obj_set_width(color_test.btn_apply, LV_PCT(100));

	nyx_label_create(win, "Corners:");

	static const char *const corner_names[] = { "Rounded", "Subtle", "Square" };
	lv_obj_t *corners = _create_row(win);
	for (u32 i = 0; i < ARRAY_SIZE(corner_names); i++)
	{
		color_test.corner_btns[i] = nyx_btn_create(corners, corner_names[i], _corners_action);
		lv_obj_set_width(color_test.corner_btns[i], LV_DPI * 5 / 3);
		nyx_obj_set_idx(color_test.corner_btns[i], i);
	}

	// Create sample text.
	nyx_label_create(win, "Accent sample:");

	lv_obj_t *lbl_test = nyx_label_create(win, NULL);
	lv_label_set_long_mode(lbl_test, LV_LABEL_LONG_MODE_WRAP);
	lv_label_set_text_static(lbl_test,
		"Lorem ipsum dolor sit amet, consectetur adipisicing elit, "
		"sed do eiusmod tempor incididunt ut labore et dolore magna aliqua.");
	lv_obj_set_width(lbl_test, LV_DPI * 261 / 23);
	color_test.label = lbl_test;

	row = _create_row(win);
	lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

	// Create sample icons.
	lv_obj_t *lbl_icons = nyx_label_create(row, NULL);
	lv_label_set_text_static(lbl_icons,
		SYMBOL_BRIGHTNESS SYMBOL_CHARGE SYMBOL_FILE SYMBOL_DRIVE SYMBOL_FILE_CODE
		SYMBOL_EDIT SYMBOL_HINT SYMBOL_DRIVE SYMBOL_KEYBOARD SYMBOL_POWER);
	color_test.icons = lbl_icons;

	// Create sample slider.
	lv_obj_t *slider_test = lv_slider_create(row);
	lv_obj_set_width(slider_test, LV_DPI * 3);
	lv_obj_set_clickable(slider_test, false);
	lv_slider_set_value(slider_test, 60, LV_ANIM_OFF);
	color_test.slider = slider_test;

	// Create sample button.
	lv_obj_t *btn_test = nyx_btn_create(row, "", NULL);
	lv_obj_set_width(btn_test, LV_DPI * 5 / 3);
	lv_obj_set_checked(btn_test, true);
	lv_obj_set_clickable(btn_test, false);
	color_test.button = btn_test;

	_show_new_nyx_color(false);
	_show_new_nyx_color(true);
	_show_corners();


	return LV_RESULT_OK;
}

typedef struct _time_edit_obj_t
{
	lv_obj_t *year;
	lv_obj_t *month;
	lv_obj_t *day;
	lv_obj_t *hour;
	lv_obj_t *min;
} time_edit_obj_t;

time_edit_obj_t clock_ctxt;

static lv_result_t _action_clock_edit(lv_obj_t *mbox, u32 btn_idx)
{

	if (btn_idx == 1)
	{
		rtc_time_t time;
		max77620_rtc_get_time(&time);
		u32 epoch = max77620_rtc_date_to_epoch(&time);

		u32 year  = lv_roller_get_selected(clock_ctxt.year) + CLOCK_MIN_YEAR;
		u32 month = lv_roller_get_selected(clock_ctxt.month) + 1;
		u32 day   = lv_roller_get_selected(clock_ctxt.day) + 1;
		u32 hour  = lv_roller_get_selected(clock_ctxt.hour);
		u32 min   = lv_roller_get_selected(clock_ctxt.min);

		switch (month)
		{
		case 2:
			if (!(year % 4) && day > 29)
				day = 29;
			else if (day > 28)
				day = 28;
			break;
		case 4:
		case 6:
		case 9:
		case 11:
			if (day > 30)
				day = 30;
			break;
		}

		time.year  = year;
		time.month = month;
		time.day   = day;
		time.hour  = hour;
		time.min   = min;

		u32 new_epoch = max77620_rtc_date_to_epoch(&time);

		// Stored in u32 and allow overflow for integer offset casting.
		n_cfg.timeoffset = new_epoch - epoch;

		// If canceled set 1 for invalidating first boot clock edit.
		if (!n_cfg.timeoffset)
			n_cfg.timeoffset = 1;
		else
		{
			// Adjust for DST between 28 march and 28 october.
			// Good enough to cover all years as week info is not valid.
			u16 md = (time.month << 8) | time.day;
			if (n_cfg.timedst && md >= 0x31C && md < 0xA1C)
				n_cfg.timeoffset -= 3600; // Store time in non DST.
			max77620_rtc_set_epoch_offset((int)n_cfg.timeoffset);
		}

		nyx_changes_made = true;
	}

	nyx_mbox_close(mbox);

	return LV_RESULT_INVALID;
}

static lv_result_t _action_clock_edit_save(lv_obj_t *mbox, u32 btn_idx)
{
	_action_clock_edit(mbox, btn_idx);

	return LV_RESULT_INVALID;
}

static lv_result_t _action_auto_dst_toggle(lv_obj_t *btn)
{
	n_cfg.timedst = !n_cfg.timedst;
	max77620_rtc_set_auto_dst(n_cfg.timedst);

	if (!n_cfg.timedst)
		lv_obj_set_checked(btn, false);
	else
		lv_obj_set_checked(btn, true);

	nyx_generic_onoff_toggle(btn);

	return LV_RESULT_OK;
}

static const u32 month_days[12] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

static lv_result_t _action_date_validation(lv_obj_t *roller)
{
	u32 year  = lv_roller_get_selected(clock_ctxt.year) + CLOCK_MIN_YEAR;
	u32 month = lv_roller_get_selected(clock_ctxt.month) + 1;
	u32 day   = lv_roller_get_selected(clock_ctxt.day) + 1;

	// Adjust max day based on year and month.
	u32 max_mon_day = month_days[month - 1];
	u32 max_feb_day = !(year % 4) ? 29 : 28;
	if (month == 2 && day > max_feb_day)
		lv_roller_set_selected(clock_ctxt.day, max_feb_day - 1, LV_ANIM_OFF);
	else if (day > max_mon_day)
		lv_roller_set_selected(clock_ctxt.day, max_mon_day - 1, LV_ANIM_OFF);

	return LV_RESULT_OK;
}

static lv_obj_t *_create_clock_roller(lv_obj_t *parent, const char *options, u32 selected, nyx_action_t action)
{
	lv_obj_t *roller = lv_roller_create(parent);
	lv_roller_set_options(roller, options, LV_ROLLER_MODE_NORMAL);
	lv_roller_set_visible_row_count(roller, 3);
	lv_roller_set_selected(roller, selected, LV_ANIM_OFF);
	if (action)
		nyx_obj_set_change_action(roller, action);

	return roller;
}

static lv_result_t _create_mbox_clock_edit(lv_obj_t *btn)
{
	static const char *mbox_btn_map[] = { "\251", "\222Done", "\222Cancel", "\251", "" };
	lv_obj_t *mbox = nyx_mbox_create("Enter #C7EA46 Date# and #C7EA46 Time# for Nyx\n"
		"Used in all file operations and menu.\n"
		"This doesn't alter the actual HW clock!",
		NULL, NULL, LV_HOR_RES / 9 * 6);

	// Get current time.
	rtc_time_t time;
	max77620_rtc_get_time_adjusted(&time);

	// Normalize year if out of range.
	if (time.year < CLOCK_MIN_YEAR)
		time.year = CLOCK_MIN_YEAR;
	else if (time.year > CLOCK_MAX_YEAR)
		time.year = CLOCK_MAX_YEAR;

	time.year -= CLOCK_MIN_YEAR;

	lv_obj_t *h1 = nyx_cont_create(nyx_mbox_get_content(mbox));
	lv_obj_set_flex_flow(h1, LV_FLEX_FLOW_ROW);
	lv_obj_set_style_pad_column(h1, LV_DPI / 20, 0);

	clock_ctxt.year = _create_clock_roller(h1, CLOCK_YEARLIST, time.year, _action_date_validation);
	clock_ctxt.month = _create_clock_roller(h1,
		"January\n"
		"February\n"
		"March\n"
		"April\n"
		"May\n"
		"June\n"
		"July\n"
		"August\n"
		"September\n"
		"October\n"
		"November\n"
		"December", time.month - 1, _action_date_validation);

	// Create day roller.
	static char days[256];
	days[0] = 0;
	for (u32 i = 1; i < 32; i++)
		s_printf(days + strlen(days), " %d \n", i);
	days[strlen(days) - 1] = 0;
	clock_ctxt.day = _create_clock_roller(h1, days, time.day - 1, _action_date_validation);

	// Create hours roller.
	static char hours[256];
	hours[0] = 0;
	for (u32 i = 0; i < 24; i++)
		s_printf(hours + strlen(hours), " %d \n", i);
	hours[strlen(hours) - 1] = 0;
	clock_ctxt.hour = _create_clock_roller(h1, hours, time.hour, NULL);
	lv_obj_set_style_margin_left(clock_ctxt.hour, LV_DPI / 2, 0);

	// Create minutes roller.
	static char minutes[512];
	minutes[0] = 0;
	for (u32 i = 0; i < 60; i++)
		s_printf(minutes + strlen(minutes), " %02d \n", i);
	minutes[strlen(minutes) - 1] = 0;
	clock_ctxt.min = _create_clock_roller(h1, minutes, time.min, NULL);

	// Add DST option.
	lv_obj_t *btn_dst = lv_button_create(nyx_mbox_get_content(mbox));
	nyx_create_onoff_button(nyx_mbox_get_content(mbox), btn_dst, SYMBOL_BRIGHTNESS" Auto Daylight Saving Time", _action_auto_dst_toggle, true);
	lv_obj_set_checked(btn_dst, n_cfg.timedst);
	nyx_generic_onoff_toggle(btn_dst);

	// If btn is empty, save options also because it was launched from boot.
	nyx_mbox_add_btns(mbox, mbox_btn_map, btn ? _action_clock_edit : _action_clock_edit_save);

	return LV_RESULT_OK;
}

void first_time_clock_edit(void *param)
{
	_create_mbox_clock_edit(NULL);
}

static lv_result_t _joycon_info_dump_action(lv_obj_t * btn)
{
	FIL fp;
	int error = 0;
	int cal_error = 0;
	bool is_l_hos = false;
	bool is_r_hos = false;
	u32 joycon_found = 0;
	bool nx_hoag = fuse_read_hw_type() == FUSE_NX_HW_TYPE_HOAG;
	jc_gamepad_rpt_t *jc_pad = jc_get_bt_pairing_info(&is_l_hos, &is_r_hos);

	char *data = malloc(SZ_16K);
	char *txt_buf = malloc(SZ_4K);

	if (!nx_hoag && !jc_pad)
		error = 255;

	// Try 2 times to get factory calibration data.
	for (u32 i = 0; i < 2; i++)
	{
		if (!error)
			cal_error = hos_dump_cal0();
		if (!cal_error)
			break;
	}

	if (cal_error && nx_hoag)
		error = cal_error;

	if (error)
		goto disabled_or_cal0_issue;

	if (nx_hoag)
		goto save_data;

	// Count valid joycon.
	joycon_found = jc_pad->bt_conn_l.type ? 1 : 0;
	if (jc_pad->bt_conn_r.type)
		joycon_found++;

	// Reset PC based for dumping.
	jc_pad->bt_conn_l.type = is_l_hos ? jc_pad->bt_conn_l.type : 0;
	jc_pad->bt_conn_r.type = is_r_hos ? jc_pad->bt_conn_r.type : 0;

save_data:
	error = sd_mount() ? 5 : 0;

	if (!error)
	{
		nx_emmc_cal0_t *cal0 = (nx_emmc_cal0_t *)cal0_buf;

		f_mkdir("switchroot");

		if (!nx_hoag)
		{
			// Save binary dump.
			memcpy(data, &jc_pad->bt_conn_l, sizeof(jc_bt_conn_t));
			memcpy(data + sizeof(jc_bt_conn_t), &jc_pad->bt_conn_r, sizeof(jc_bt_conn_t));

			error = sd_save_to_file((u8 *)data, sizeof(jc_bt_conn_t) * 2, "switchroot/joycon_mac.bin") ? 4 : 0;

			// Save readable dump.
			data[0] = 0;
			for (u32 i = 0; i < 2; i++)
			{
				jc_bt_conn_t *bt = !i ? &jc_pad->bt_conn_l : &jc_pad->bt_conn_r;
				s_printf(data + strlen(data),
					"[joycon_0%d]\ntype=%d\nmac=%02X:%02X:%02X:%02X:%02X:%02X\n"
					"host=%02X:%02X:%02X:%02X:%02X:%02X\n"
					"ltk=%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X\n\n",
					i, bt->type, bt->mac[0], bt->mac[1], bt->mac[2], bt->mac[3], bt->mac[4], bt->mac[5],
					bt->host_mac[0], bt->host_mac[1], bt->host_mac[2], bt->host_mac[3], bt->host_mac[4], bt->host_mac[5],
					bt->ltk[0], bt->ltk[1], bt->ltk[2], bt->ltk[3], bt->ltk[4], bt->ltk[5], bt->ltk[6], bt->ltk[7],
					bt->ltk[8], bt->ltk[9], bt->ltk[10], bt->ltk[11], bt->ltk[12], bt->ltk[13], bt->ltk[14], bt->ltk[15]);
			}

			if (!error)
				error = f_open(&fp, "switchroot/joycon_mac.ini", FA_WRITE | FA_CREATE_ALWAYS) ? 4 : 0;
			if (!error)
			{
				f_puts(data, &fp);
				f_close(&fp);
			}

			// Save IMU Calibration data.
			if (!error && !cal_error)
			{
				s_printf(data,
					"imu_type=%d\n\n"
					"acc_cal_off_x=0x%X\n"
					"acc_cal_off_y=0x%X\n"
					"acc_cal_off_z=0x%X\n"
					"acc_cal_scl_x=0x%X\n"
					"acc_cal_scl_y=0x%X\n"
					"acc_cal_scl_z=0x%X\n\n"

					"gyr_cal_off_x=0x%X\n"
					"gyr_cal_off_y=0x%X\n"
					"gyr_cal_off_z=0x%X\n"
					"gyr_cal_scl_x=0x%X\n"
					"gyr_cal_scl_y=0x%X\n"
					"gyr_cal_scl_z=0x%X\n\n"

					"device_bt_mac=%02X:%02X:%02X:%02X:%02X:%02X\n",
					cal0->console_6axis_sensor_type,
					cal0->acc_offset[0],  cal0->acc_offset[1],  cal0->acc_offset[2],
					cal0->acc_scale[0],   cal0->acc_scale[1],   cal0->acc_scale[2],
					cal0->gyro_offset[0], cal0->gyro_offset[1], cal0->gyro_offset[2],
					cal0->gyro_scale[0],  cal0->gyro_scale[1],  cal0->gyro_scale[2],
					cal0->bd_mac[0], cal0->bd_mac[1], cal0->bd_mac[2], cal0->bd_mac[3], cal0->bd_mac[4], cal0->bd_mac[5]);

				error = f_open(&fp, "switchroot/switch.cal", FA_WRITE | FA_CREATE_ALWAYS) ? 4 : 0;
				if (!error)
				{
					f_puts(data, &fp);
					f_close(&fp);
				}
			}
		}
		else
		{
			jc_calib_t *stick_cal_l = (jc_calib_t *)cal0->analog_stick_cal_l;
			jc_calib_t *stick_cal_r = (jc_calib_t *)cal0->analog_stick_cal_r;

			// Save Lite Gamepad and IMU Calibration data.
			// Actual max/min are right/left and up/down offsets.
			// Sticks: 0x23: H1 (Hosiden), 0x25: H5 (Hosiden), 0x41: F1 (FIT), ?add missing?
			s_printf(data,
				"lite_cal_l_type=0x%X\n"
				"lite_cal_lx_lof=0x%X\n"
				"lite_cal_lx_cnt=0x%X\n"
				"lite_cal_lx_rof=0x%X\n"
				"lite_cal_ly_dof=0x%X\n"
				"lite_cal_ly_cnt=0x%X\n"
				"lite_cal_ly_uof=0x%X\n\n"

				"lite_cal_r_type=0x%X\n"
				"lite_cal_rx_lof=0x%X\n"
				"lite_cal_rx_cnt=0x%X\n"
				"lite_cal_rx_rof=0x%X\n"
				"lite_cal_ry_dof=0x%X\n"
				"lite_cal_ry_cnt=0x%X\n"
				"lite_cal_ry_uof=0x%X\n\n"

				"imu_type=%d\n\n"
				"acc_cal_off_x=0x%X\n"
				"acc_cal_off_y=0x%X\n"
				"acc_cal_off_z=0x%X\n"
				"acc_cal_scl_x=0x%X\n"
				"acc_cal_scl_y=0x%X\n"
				"acc_cal_scl_z=0x%X\n\n"

				"gyr_cal_off_x=0x%X\n"
				"gyr_cal_off_y=0x%X\n"
				"gyr_cal_off_z=0x%X\n"
				"gyr_cal_scl_x=0x%X\n"
				"gyr_cal_scl_y=0x%X\n"
				"gyr_cal_scl_z=0x%X\n\n"

				"device_bt_mac=%02X:%02X:%02X:%02X:%02X:%02X\n",
				cal0->analog_stick_type_l,
				stick_cal_l->x_min, stick_cal_l->x_center, stick_cal_l->x_max,
				stick_cal_l->y_min, stick_cal_l->y_center, stick_cal_l->y_max,
				cal0->analog_stick_type_r,
				stick_cal_r->x_min, stick_cal_r->x_center, stick_cal_r->x_max,
				stick_cal_r->y_min, stick_cal_r->y_center, stick_cal_r->y_max,
				cal0->console_6axis_sensor_type,
				cal0->acc_offset[0],  cal0->acc_offset[1],  cal0->acc_offset[2],
				cal0->acc_scale[0],   cal0->acc_scale[1],   cal0->acc_scale[2],
				cal0->gyro_offset[0], cal0->gyro_offset[1], cal0->gyro_offset[2],
				cal0->gyro_scale[0],  cal0->gyro_scale[1],  cal0->gyro_scale[2],
				cal0->bd_mac[0], cal0->bd_mac[1], cal0->bd_mac[2], cal0->bd_mac[3], cal0->bd_mac[4], cal0->bd_mac[5]);
			if (!error)
				error = f_open(&fp, "switchroot/switch.cal", FA_WRITE | FA_CREATE_ALWAYS) ? 4 : 0;
			if (!error)
			{
				f_puts(data, &fp);
				f_close(&fp);
			}
		}

		sd_unmount();
	}

disabled_or_cal0_issue:;

	static const char *mbox_btn_map[] = { "\251", "\222OK", "\251", "" };
	lv_obj_t *mbox = nyx_mbox_create(NULL, NULL, NULL, LV_HOR_RES / 9 * 5);
	lv_obj_set_width(mbox, LV_HOR_RES / 9 * 5);

	if (!error)
	{
		if (!nx_hoag)
		{
			s_printf(txt_buf,
				"Dumping to SD card finished!\n"
				"Saved to: #C7EA46 switchroot/joycon_mac.[bin/ini]#\n\n");

			bool success = true;

			// Check if pairing info was found.
			if (joycon_found == 2)
				strcat(txt_buf, "#C7EA46 Success!#\n#C7EA46 Found 2 out of 2 Joy-Con pairing data!#\n");
			else
			{
				s_printf(txt_buf + strlen(txt_buf), "#FF8000 Failed!#\n#FF8000 Warning:# Found #FFDD00 %d out of 2# pairing data!\n", joycon_found);
				success = false;
			}

			// Check if pairing was done in HOS.
			if (is_l_hos && is_r_hos)
				strcat(txt_buf, "#C7EA46 Both pairing data are HOS based!#");
			else if (!is_l_hos && is_r_hos)
			{
				strcat(txt_buf, "#FF8000 Warning:# #FFDD00 Left# pairing data is not HOS based!");
				success = false;
			}
			else if (is_l_hos && !is_r_hos)
			{
				strcat(txt_buf, "#FF8000 Warning:# #FFDD00 Right# pairing data is not HOS based!");
				success = false;
			}
			else
			{
				strcat(txt_buf, "#FF8000 Warning:# #FFDD00 No# pairing data is HOS based!");
				success = false;
			}

			if (!success)
				strcat(txt_buf,
					"\n\n#FFDD00 Make sure that both Joy-Con are connected,#\n"
					"#FFDD00 and that you paired them in HOS!#");

			if (cal_error)
				s_printf(txt_buf + strlen(txt_buf), "\n\n#FF8000 Warning: Failed (%d) to get IMU calibration!#", cal_error);
		}
		else
		{
			s_printf(txt_buf,
				"Dumping to SD card finished!\n"
				"Saved to: #C7EA46 switchroot/switch.cal#\n\n");
			strcat(txt_buf, "#C7EA46 Success!#\n#C7EA46 Found Lite Gamepad data!#\n");
		}
	}
	else
	{
		if (!nx_hoag)
			s_printf(txt_buf, "#FFDD00 Failed to dump Joy-Con pairing info!#\n#FFDD00 Error: %d#", error);
		else
			s_printf(txt_buf, "#FFDD00 Failed to get Lite Gamepad info!#\n#FFDD00 Error: %d#", error);
	}

	nyx_mbox_set_text(mbox, txt_buf);

	nyx_mbox_add_btns(mbox, mbox_btn_map, NULL);


	free(txt_buf);
	free(data);

	return LV_RESULT_OK;
}

static lv_result_t _tv_mode_action(lv_obj_t *ddlist)
{
	u32 new_selection = lv_dropdown_get_selected(ddlist);
	if (n_cfg.tv_mode != new_selection)
	{
		n_cfg.tv_mode = new_selection;
		nyx_changes_made = true;
		nyx_dock_restart();
	}

	return LV_RESULT_OK;
}

static lv_result_t _home_screen_action(lv_obj_t *ddlist)
{
	u32 new_selection = lv_dropdown_get_selected(ddlist);
	if (n_cfg.home_screen != new_selection)
	{
		n_cfg.home_screen = new_selection;
		nyx_changes_made = true;
	}

	return LV_RESULT_OK;
}

static void _display_option_apply()
{
	create_nyx_config_entry(true);
	reload_nyx(NULL, false);
}

static lv_result_t _text_size_action(lv_obj_t *ddlist)
{
	u32 large = lv_dropdown_get_selected(ddlist);
	if (n_cfg.large_text != large)
	{
		n_cfg.large_text = large;
		_display_option_apply();
	}

	return LV_RESULT_OK;
}

static lv_result_t _high_contrast_action(lv_obj_t *btn)
{
	n_cfg.high_contrast = !n_cfg.high_contrast;
	nyx_generic_onoff_toggle(btn);
	_display_option_apply();

	return LV_RESULT_OK;
}

static lv_result_t _reduce_motion_action(lv_obj_t *btn)
{
	n_cfg.reduce_motion = !n_cfg.reduce_motion;
	nyx_generic_onoff_toggle(btn);
	_display_option_apply();

	return LV_RESULT_OK;
}

static lv_obj_t *_create_dropdown_row(lv_obj_t *parent, const char *name, const char *options, u32 selected, nyx_action_t action)
{
	lv_obj_t *row = nyx_cont_create(parent);
	lv_obj_set_width(row, LV_PCT(100));
	lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_style_pad_hor(row, LV_DPI / 4, 0);

	nyx_label_create(row, name);

	lv_obj_t *ddlist = lv_dropdown_create(row);
	lv_dropdown_set_options(ddlist, options);
	lv_dropdown_set_symbol(ddlist, SYMBOL_DOWN);
	lv_dropdown_set_selected(ddlist, selected);
	lv_obj_set_width(ddlist, LV_DPI * 5 / 2);
	if (hekate_bg)
		lv_obj_set_style_bg_opa(ddlist, 180, 0);
	nyx_obj_set_change_action(ddlist, action);

	return ddlist;
}

static lv_obj_t *_create_onoff_row(lv_obj_t *parent, const char *name, nyx_action_t action, bool on)
{
	lv_obj_t *btn = lv_button_create(parent);
	nyx_create_onoff_button(parent, btn, name, action, true);
	lv_obj_set_checked(btn, on);
	nyx_generic_onoff_toggle(btn);

	return btn;
}

static lv_obj_t *_create_options_hint(lv_obj_t *parent, const char *text)
{
	lv_obj_t *label = nyx_hint_create(parent, text);
	lv_obj_set_style_pad_hor(label, LV_DPI / 4, 0);

	return label;
}

/// Writes changed settings to hekate_ipl.ini and nyx.ini
static void _options_autosave(void *param)
{
	if (ini_changes_made)
	{
		ini_changes_made = false;
		bool mounted = sd_get_card_mounted();
		if (sd_mount() || create_config_entry())
			nyx_toast(SYMBOL_WARNING" Couldn't save the settings");
		if (!mounted)
			sd_unmount();
	}

	if (nyx_changes_made)
	{
		nyx_changes_made = false;
		if (create_nyx_config_entry(false))
			nyx_toast(SYMBOL_WARNING" Couldn't save the settings");
	}
}


enum
{
	OPT_BOOT,
	OPT_LAUNCH,
	OPT_LOOK,
	OPT_DISPLAY,
	OPT_CONN,
	OPT_SYSTEM,
	OPT_PAGES
};

static lv_obj_t *opt_cats[OPT_PAGES];
static lv_obj_t *opt_pages[OPT_PAGES];

/// Shows the page of a sidebar category
static lv_result_t _options_page_action(lv_obj_t *btn)
{
	nyx_sidebar_select(btn);
	for (u32 i = 0; i < OPT_PAGES; i++)
		lv_obj_set_hidden(opt_pages[i], opt_cats[i] != btn);

	return LV_RESULT_OK;
}

/// Adds a sidebar category and returns its page
static lv_obj_t *_create_options_page(lv_obj_t *sidebar, lv_obj_t *pane, u32 idx, const char *symbol, const char *name)
{
	lv_obj_t *btn = nyx_sidebar_add(sidebar, symbol, name, _options_page_action);

	lv_obj_t *page = nyx_cont_create(pane);
	lv_obj_set_width(page, LV_PCT(100));
	lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_style_pad_row(page, LV_DPI / 12, 0);

	opt_cats[idx]  = btn;
	opt_pages[idx] = page;

	return page;
}

/// Full width row with a slider on the right
static lv_obj_t *_create_slider_row(lv_obj_t *parent, const char *name, int32_t min, int32_t max, int32_t value, nyx_action_t action)
{
	lv_obj_t *row = nyx_cont_create(parent);
	lv_obj_set_size(row, LV_PCT(100), LV_DPI / 2);
	lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_style_pad_left(row, LV_DPI / 4, 0);
	lv_obj_set_style_pad_right(row, LV_DPI / 4 + 12, 0);

	nyx_label_create(row, name);

	lv_obj_t *slider = lv_slider_create(row);
	lv_obj_set_width(slider, LV_DPI * 5 / 2 - 24);
	lv_slider_set_range(slider, min, max);
	lv_slider_set_value(slider, value, LV_ANIM_OFF);
	nyx_obj_set_change_action(slider, action);

	return slider;
}

static lv_result_t _layout_action(lv_obj_t *ddlist)
{
	u32 classic = lv_dropdown_get_selected(ddlist);
	if (n_cfg.classic != classic)
	{
		n_cfg.classic = classic;
		_display_option_apply();
	}

	return LV_RESULT_OK;
}

static void _create_sep(lv_obj_t *parent)
{
	lv_obj_t *line = nyx_line_create(parent, LV_PCT(100), 1);
	lv_obj_set_style_margin_ver(line, LV_DPI / 14, 0);
}

static void _set_classic_flex(lv_obj_t *parent)
{
	lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
	lv_obj_set_style_pad_top(parent, LV_DPI / 6, 0);
}

/// Nyx Settings window of the classic layout
lv_result_t create_win_nyx_options(lv_obj_t *parent_btn)
{
	lv_obj_t *win = nyx_create_standard_window(SYMBOL_HOME" Nyx Settings", NULL);
	_set_classic_flex(win);

	lv_obj_t *c1 = nyx_section_create(win, NULL, (LV_HOR_RES / 9) * 4);
	lv_obj_t *c2 = nyx_section_create(win, NULL, (LV_HOR_RES / 9) * 4);

	nyx_btn_create(c1, SYMBOL_COPY" Color Theme", _create_window_nyx_colors);
	nyx_btn_create(c1, SYMBOL_CAMERA" Wallpaper", _create_window_wallpaper);

	_create_sep(c1);

	_create_dropdown_row(c1, SYMBOL_HOME" Home Screen",
		"Main menu\n"
		"All Configs\n"
		"Launch\n"
		"More Configs",
		n_cfg.home_screen, _home_screen_action);
	_create_options_hint(c1, "#FF8000 All Configs# fills empty Launch slots with More Configs.");

	_create_sep(c1);

	_create_onoff_row(c1, SYMBOL_GPS" 5 Entries Per Row", _entries_columns_action, n_cfg.entries_5_col);
	_create_onoff_row(c1, SYMBOL_LIST" Launch List", _launch_list_action, n_cfg.launch_list);
	nyx_btn_create(c1, SYMBOL_EDIT" Boot Entries", create_window_boot_entries);

	_create_sep(c1);

	_create_onoff_row(c1, SYMBOL_USB" USB Control", _usb_ctrl_action, n_cfg.usb_ctrl);
	_create_options_hint(c1, "Control the console from a PC over USB.");

	_create_onoff_row(c1, SYMBOL_KEYBOARD" Bluetooth", _bluetooth_action, n_cfg.bt_enable);
	_create_options_hint(c1, "Use Joy-Cons wirelessly. Attach each one once to pair.");

	nyx_btn_create(c2, SYMBOL_DOWNLOAD" Dump Joy-Con BT", _joycon_info_dump_action);
	nyx_hint_create(c2, "Save the Joy-Con pairing keys for #C7EA46 Android# and #C7EA46 Linux#.");

	_create_sep(c2);

	_create_dropdown_row(c2, SYMBOL_MODULES_ALT" Data Verification",
		"Off (Fastest)\n"
		"Sparse (Fast)\n"
		"Full (Slow)\n"
		"Full (Hashes)",
		n_cfg.verification, _data_verification_action);
	_create_options_hint(c2, "How backups and restores are checked.");

	_create_dropdown_row(c2, SYMBOL_BRIGHTNESS" TV Resolution",
		"1080p\n"
		"720p",
		n_cfg.tv_mode, _tv_mode_action);

	nyx_btn_create(c2, SYMBOL_CLOCK" Date & Time", _create_mbox_clock_edit);

	_create_sep(c2);

	_create_dropdown_row(c2, "Layout",
		"Sidebar\n"
		"Classic",
		n_cfg.classic, _layout_action);
	_create_dropdown_row(c2, "Text Size",
		"Normal\n"
		"Large",
		n_cfg.large_text, _text_size_action);
	_create_onoff_row(c2, "High Contrast", _high_contrast_action, n_cfg.high_contrast);
	_create_onoff_row(c2, "Reduce Motion", _reduce_motion_action, n_cfg.reduce_motion);
	_create_options_hint(c2, "Changing these reloads Nyx.");

	return LV_RESULT_OK;
}

/// Options tab of the classic layout, returns the Auto Boot button
static lv_obj_t *_create_tab_options_classic(lv_obj_t *parent)
{
	_set_classic_flex(parent);

	lv_obj_t *c1 = nyx_section_create(parent, NULL, (LV_HOR_RES / 9) * 4);
	lv_obj_t *c2 = nyx_section_create(parent, NULL, (LV_HOR_RES / 9) * 4);

	lv_obj_t *btn = lv_button_create(c1);
	nyx_create_onoff_button(c1, btn, SYMBOL_GPS" Auto Boot", _autoboot_hide_delay_action, true);
	autoboot_btn = btn;
	_create_options_hint(c1, "Choose the entry or payload to boot when injecting.");

	_create_sep(c1);

	_create_dropdown_row(c1, SYMBOL_CLOCK" Boot Time Delay",
		"No bootlogo\n"
		"1 second\n"
		"2 seconds\n"
		"3 seconds\n"
		"4 seconds\n"
		"5 seconds\n"
		"6 seconds",
		h_cfg.bootwait, _autoboot_delay_action);
	_create_options_hint(c1, "Press #FF8000 VOL-# during the logo to open Enodia.");

	_create_sep(c1);

	_create_onoff_row(c1, SYMBOL_CHIP" Auto NoGC", auto_nogc_toggle, h_cfg.autonogc);
	_create_options_hint(c1, "Apply the NoGC patch when the fuses are older than the firmware.");


	_create_onoff_row(c2, SYMBOL_POWER" Auto HOS Power Off", auto_hos_poweroff_toggle, h_cfg.autohosoff);
	_create_options_hint(c2, "Power off on the next injection after a HOS shutdown.");

	_create_sep(c2);

	_create_slider_row(c2, SYMBOL_BRIGHTNESS" Backlight", 30, 220, h_cfg.backlight, _slider_brightness_action);

	_create_sep(c2);

	_create_onoff_row(c2, SYMBOL_REFRESH" Update Reboot 2 Payload", _update_r2p_action, h_cfg.updater2p);
	_create_options_hint(c2, "Keep the reboot payload on Enodia when an entry uses #FF8000 FSS0#.");

	_create_sep(c2);

	_create_onoff_row(c2, SYMBOL_SHUFFLE" Boot Last Entry", _boot_last_action, n_cfg.boot_last);
	_create_options_hint(c2, "Auto Boot the entry you launched last. Payloads are skipped.");

	return btn;
}

void create_tab_options(lv_obj_t *parent)
{
	if (n_cfg.classic)
	{
		_autoboot_hide_delay_action(_create_tab_options_classic(parent));
		nyx_task_create(_options_autosave, 1000, NULL);
		return;
	}

	lv_obj_t *sidebar = nyx_sidebar_create(parent, LV_HOR_RES * 2 / 9);

	lv_obj_t *pane = nyx_cont_create(parent);
	lv_obj_set_height(pane, LV_PCT(100));
	lv_obj_set_flex_grow(pane, 1);
	lv_obj_set_style_pad_right(pane, LV_DPI / 4, 0);
	lv_obj_set_scrollable(pane, true);
	lv_obj_set_scroll_dir(pane, LV_DIR_VER);

	lv_obj_t *boot = _create_options_page(sidebar, pane, OPT_BOOT, SYMBOL_POWER, "Boot");

	lv_obj_t *btn = lv_button_create(boot);
	nyx_create_onoff_button(boot, btn, "Auto Boot", _autoboot_hide_delay_action, true);
	autoboot_btn = btn;

	_create_dropdown_row(boot, "Boot Time Delay",
		"No bootlogo\n"
		"1 second\n"
		"2 seconds\n"
		"3 seconds\n"
		"4 seconds\n"
		"5 seconds\n"
		"6 seconds",
		h_cfg.bootwait, _autoboot_delay_action);
	_create_options_hint(boot, "Press #FF8000 VOL-# during the logo to open Enodia.");

	_create_onoff_row(boot, "Boot Last Entry", _boot_last_action, n_cfg.boot_last);
	_create_options_hint(boot, "Auto Boot the entry you launched last. Payloads are skipped.");

	_create_onoff_row(boot, "Auto HOS Power Off", auto_hos_poweroff_toggle, h_cfg.autohosoff);
	_create_options_hint(boot, "Power off on the next injection after a HOS shutdown.");

	lv_obj_t *launch = _create_options_page(sidebar, pane, OPT_LAUNCH, SYMBOL_HOME, "Launch");

	_create_dropdown_row(launch, "Home Screen",
		"Main menu\n"
		"All Configs\n"
		"Launch\n"
		"More Configs",
		n_cfg.home_screen, _home_screen_action);
	_create_options_hint(launch, "#FF8000 All Configs# fills empty Launch slots with More Configs.");

	_create_onoff_row(launch, "Launch List", _launch_list_action, n_cfg.launch_list);
	_create_options_hint(launch, "Show the entries as a list instead of icons.");

	_create_onoff_row(launch, "5 Entries Per Row", _entries_columns_action, n_cfg.entries_5_col);

	nyx_link_row_create(launch, NULL, "Boot Entries", NULL, create_window_boot_entries);
	_create_options_hint(launch, "Add, edit, reorder or hide the Launch entries.");

	lv_obj_t *look = _create_options_page(sidebar, pane, OPT_LOOK, SYMBOL_EDIT, "Appearance");

	nyx_link_row_create(look, NULL, "Color Theme", NULL, _create_window_nyx_colors);
	nyx_link_row_create(look, NULL, "Wallpaper", NULL, _create_window_wallpaper);

	_create_dropdown_row(look, "Text Size",
		"Normal\n"
		"Large",
		n_cfg.large_text, _text_size_action);
	_create_onoff_row(look, "High Contrast", _high_contrast_action, n_cfg.high_contrast);
	_create_onoff_row(look, "Reduce Motion", _reduce_motion_action, n_cfg.reduce_motion);
	_create_dropdown_row(look, "Layout",
		"Sidebar\n"
		"Classic",
		n_cfg.classic, _layout_action);
	_create_options_hint(look, "Changing these reloads Nyx.");

	lv_obj_t *disp = _create_options_page(sidebar, pane, OPT_DISPLAY, SYMBOL_BRIGHTNESS, "Display");

	_create_slider_row(disp, "Backlight", 30, 220, h_cfg.backlight, _slider_brightness_action);

	_create_dropdown_row(disp, "TV Resolution",
		"1080p\n"
		"720p",
		n_cfg.tv_mode, _tv_mode_action);
	_create_options_hint(disp, "720p shows the screen without scaling.");

	lv_obj_t *conn = _create_options_page(sidebar, pane, OPT_CONN, SYMBOL_USB, "Connections");

	_create_onoff_row(conn, "USB Control", _usb_ctrl_action, n_cfg.usb_ctrl);
	_create_options_hint(conn, "Control the console from a PC over USB.");

	_create_onoff_row(conn, "Bluetooth", _bluetooth_action, n_cfg.bt_enable);
	_create_options_hint(conn, "Use Joy-Cons wirelessly. Attach each one once to pair.");

	nyx_link_row_create(conn, NULL, "Dump Joy-Con BT", NULL, _joycon_info_dump_action);
	_create_options_hint(conn, "Save the Joy-Con pairing keys for #C7EA46 Android# and #C7EA46 Linux#.");

	lv_obj_t *sys = _create_options_page(sidebar, pane, OPT_SYSTEM, SYMBOL_SETTINGS, "System");

	_create_onoff_row(sys, "Auto NoGC", auto_nogc_toggle, h_cfg.autonogc);
	_create_options_hint(sys, "Apply the NoGC patch when the fuses are older than the firmware.");

	_create_onoff_row(sys, "Update Reboot 2 Payload", _update_r2p_action, h_cfg.updater2p);
	_create_options_hint(sys, "Keep the reboot payload on Enodia when an entry uses #FF8000 FSS0#.");

	_create_dropdown_row(sys, "Data Verification",
		"Off (Fastest)\n"
		"Sparse (Fast)\n"
		"Full (Slow)\n"
		"Full (Hashes)",
		n_cfg.verification, _data_verification_action);
	_create_options_hint(sys, "How backups and restores are checked.");

	nyx_link_row_create(sys, NULL, "Date & Time", NULL, _create_mbox_clock_edit);

	_options_page_action(opt_cats[OPT_BOOT]);

	_autoboot_hide_delay_action(btn);

	nyx_task_create(_options_autosave, 1000, NULL);
}
