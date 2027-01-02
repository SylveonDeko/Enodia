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

#ifndef _GUI_H_
#define _GUI_H_

#include <libs/lvgl/lvgl.h>
#include "../gfx/nyx_theme.h"

#define LV_DPI 100

typedef lv_result_t (*nyx_action_t)(lv_obj_t *obj);
typedef lv_result_t (*nyx_mbox_action_t)(lv_obj_t *mbox, u32 btn_idx);

typedef struct _emmc_tool_gui_t
{
	lv_obj_t *label_log;
	lv_obj_t *label_info;
	lv_obj_t *label_pct;
	lv_obj_t *label_rate;
	lv_obj_t *bar_verify;
	lv_obj_t *label_finish;
	lv_obj_t *bar;
	lv_color_t bar_teal_bg;
	lv_color_t bar_teal_ind;
	lv_color_t bar_white_bg;
	lv_color_t bar_white_ind;
	lv_color_t bar_orange_bg;
	lv_color_t bar_orange_ind;
	char *txt_buf;
	char *base_path;
	bool raw_emummc;
} emmc_tool_gui_t;

typedef struct _gui_status_bar_ctx
{
	lv_obj_t *bar_bg;
	lv_obj_t *time_temp;
	lv_obj_t *battery;
	lv_obj_t *battery_more;
	lv_obj_t *usb;
} gui_status_bar_ctx;

extern lv_obj_t *payload_list;
extern lv_obj_t *autorcm_btn;
extern lv_obj_t *close_btn;

extern lv_image_dsc_t *icon_switch;
extern lv_image_dsc_t *icon_payload;
extern lv_image_dsc_t *icon_lakka;

extern lv_image_dsc_t *hekate_bg;

extern char *text_color;

extern gui_status_bar_ctx status_bar;

// Runs action on a click of obj
void nyx_obj_set_action(lv_obj_t *obj, nyx_action_t action);
nyx_action_t nyx_obj_get_action(lv_obj_t *obj);
// Long press action
void nyx_obj_set_long_action(lv_obj_t *obj, nyx_action_t action);
// Runs action when the value of a slider, dropdown or roller changes
void nyx_obj_set_change_action(lv_obj_t *obj, nyx_action_t action);
// Semi transparent look for buttons drawn over the custom background
void nyx_btn_bg_transp(lv_obj_t *btn);
// Accent filled look for the main action of a window
void nyx_btn_set_primary(lv_obj_t *btn);

// Modal message box
bool nyx_sd_is_missing();
lv_obj_t *nyx_mbox_create(const char *text, const char * const *btn_map, nyx_mbox_action_t action, int32_t width);
void nyx_mbox_add_btns(lv_obj_t *mbox, const char * const *btn_map, nyx_mbox_action_t action);
void nyx_mbox_set_text(lv_obj_t *mbox, const char *text);
lv_obj_t *nyx_mbox_get_label(lv_obj_t *mbox);
lv_obj_t *nyx_mbox_get_content(lv_obj_t *mbox);
lv_obj_t *nyx_mbox_from_obj(lv_obj_t *obj);
void nyx_mbox_close(lv_obj_t *mbox);
lv_result_t nyx_mbox_close_action(lv_obj_t *mbox, u32 btn_idx);
void nyx_mbox_auto_close(lv_obj_t *mbox, u32 delay_ms);
// Short notice above the bottom bar that fades out by itself
lv_obj_t *nyx_toast(const char *text);
// Text recolor hook
lv_color_t nyx_recolor_remap(lv_color_t color);
// On screen cancel for long operations
lv_obj_t *nyx_op_cancel_create(lv_obj_t *win);
void nyx_op_cancel_end();
bool nyx_op_cancel_check();

// Timer that calls cb with param, LVGL 5 task style
lv_timer_t *nyx_task_create(void (*cb)(void *param), u32 period, void *param);
void nyx_task_once(void (*cb)(void *param), void *param);
void nyx_task_del(lv_timer_t *task);

// Full screen window above the status bar
lv_obj_t *nyx_create_standard_window(const char *win_title, nyx_action_t close_action);
// Any object inside a window works as win for these
lv_obj_t *nyx_win_from_obj(lv_obj_t *obj);
lv_obj_t *nyx_win_get_header(lv_obj_t *win);
lv_obj_t *nyx_win_get_content(lv_obj_t *win);
lv_obj_t *nyx_win_get_footer(lv_obj_t *win);
// Footer buttons sit at the bottom right next to Close, the left variant starts from the other edge
lv_obj_t *nyx_win_add_btn(lv_obj_t *win, const char *text, nyx_action_t action);
lv_obj_t *nyx_win_add_btn_left(lv_obj_t *win, const char *text, nyx_action_t action);
lv_obj_t *nyx_win_add_toggle_left(lv_obj_t *win, const char *text, nyx_action_t action);
void nyx_win_close(lv_obj_t *obj);
lv_result_t nyx_win_close_action(lv_obj_t *btn);
void nyx_window_toggle_buttons(lv_obj_t *win, bool disable);

// Checkable full width row with a switch
void nyx_create_onoff_button(lv_obj_t *parent, lv_obj_t *btn, const char *btn_name, nyx_action_t action, bool transparent);
lv_result_t nyx_generic_onoff_toggle(lv_obj_t *btn);

lv_obj_t *nyx_label_create(lv_obj_t *parent, const char *text);
lv_obj_t *nyx_btn_create(lv_obj_t *parent, const char *text, nyx_action_t action);
lv_obj_t *nyx_btn_get_label(lv_obj_t *btn);
lv_obj_t *nyx_hint_create(lv_obj_t *parent, const char *text);
// Flex column with an optional title and separator line
lv_obj_t *nyx_section_create(lv_obj_t *parent, const char *title, int32_t width);
lv_obj_t *nyx_cont_create(lv_obj_t *parent);
lv_obj_t *nyx_line_create(lv_obj_t *parent, int32_t width, int32_t height);
// Makes the d-pad enter a list on its checked item and click items as they get focus
void nyx_nav_list_set(lv_obj_t *list);
// Window body inside a parent, without a title or close button. Returns its content
lv_obj_t *nyx_create_panel(lv_obj_t *parent);
// Lays out a tab as a category sidebar and a pane next to it. Returns the sidebar
lv_obj_t *nyx_sidebar_create(lv_obj_t *parent, int32_t width);
// Category button of a sidebar
lv_obj_t *nyx_sidebar_add(lv_obj_t *sidebar, const char *symbol, const char *name, nyx_action_t action);
// Full width row that opens something, with an optional symbol, a hint under the name and an arrow
lv_obj_t *nyx_link_row_create(lv_obj_t *parent, const char *symbol, const char *name, const char *hint, nyx_action_t action);
// Marks a category as the one shown
void nyx_sidebar_select(lv_obj_t *btn);
lv_obj_t *nyx_list_create(lv_obj_t *parent);
void nyx_bar_set_colors(lv_obj_t *bar, lv_color_t bg, lv_color_t ind);
lv_obj_t *nyx_list_add(lv_obj_t *list, const char *symbol, const char *text, nyx_action_t action);
const char *nyx_list_get_btn_text(lv_obj_t *btn);
void nyx_obj_set_idx(lv_obj_t *obj, u32 idx);
u32 nyx_obj_get_idx(lv_obj_t *obj);

lv_image_dsc_t *bmp_to_lvimg_obj(const char *path);
void reload_nyx(lv_obj_t *obj, bool force);
bool nyx_emmc_check_battery_enough();
void manual_system_maintenance(bool refresh);
void nyx_load_and_run();
void nyx_launch_hos(u8 idx, u8 more_cfg);
//! Reboot to hekate, or OFW with fuses bypassed.
void nyx_reboot(bool ofw);
void nyx_chainload(void *entry);
// Status bar text for USB control: 0 hidden, 1 enabled, 2 connected to a host
void nyx_status_bar_usb(u32 state);

#endif
