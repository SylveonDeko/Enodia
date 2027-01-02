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
#include "gui_emummc_tools.h"
#include "gui_tools.h"
#include "gui_info.h"
#include "gui_options.h"
#include "gui_bt.h"
#include "gui_dock.h"
#include "gui_entries.h"
#include "gui_jctest.h"
#include <libs/lvgl/lvgl.h>
#include "../gfx/logos-enodia.h"
#include "../gfx/logos-gui.h"

#include "../config.h"
#include <soc/nyx64.h>
#include <arch64.h>
#include <display/dp.h>
#include <usb/usb_hekate.h>
#include <libs/fatfs/ff.h>

#define NYX_INDEV_READ_PERIOD LV_DEF_REFR_PERIOD
#define NYX_FADE_TIME         150
#define NYX_HEADER_HEIGHT     64
#define NYX_FOOTER_HEIGHT     64
#define NYX_WIN_HEIGHT        656
#define NYX_UFLAG_WIN         0
#define NYX_UFLAG_FOOTER      1
#define NYX_UFLAG_NAV_LIST    2

extern volatile boot_cfg_t *b_cfg;
extern volatile nyx_storage_t *nyx_str;

extern lv_result_t launch_payload(lv_obj_t *btn);

static bool disp_init_done = false;
static vic_surface_t vic_sfc;
static bool do_auto_reload = false;
static lv_display_t *nyx_disp;
static void *fb_front = (void *)NYX_FB2_ADDRESS;

static bool _obj_is_win(lv_obj_t *obj);
static void _nav_stop();

lv_obj_t *payload_list;
lv_obj_t *autorcm_btn;
lv_obj_t *close_btn;

lv_image_dsc_t *icon_switch;
lv_image_dsc_t *icon_payload;
lv_image_dsc_t *icon_lakka;

lv_image_dsc_t *hekate_bg;

char *text_color;

typedef struct _jc_lv_driver_t
{
	lv_indev_t *indev_jc;
	lv_indev_t *indev_touch;
// NYX_INDEV_READ_PERIOD * JC_CAL_MAX_STEPS = 264 ms
#define JC_CAL_MAX_STEPS (264 / NYX_INDEV_READ_PERIOD)

// Cursor speed divider per input read
#define JC_CURSOR_DIV    (30 * 33 / NYX_INDEV_READ_PERIOD)
	u32 calibration_step;
	u16 cx_max;
	u16 cx_min;
	u16 cy_max;
	u16 cy_min;
	s16 pos_x;
	s16 pos_y;
	s16 pos_last_x;
	s16 pos_last_y;
	lv_obj_t *cursor;
	u32 cursor_timeout;
	bool cursor_hidden;
	u32 console_timeout;
} jc_lv_driver_t;

static jc_lv_driver_t jc_drv_ctx;

gui_status_bar_ctx status_bar;

typedef struct _nyx_task_t
{
	void (*cb)(void *param);
	void *param;
	u32 period;
	u32 last_run;
	bool once;
} nyx_task_t;

static void _task_run(lv_timer_t *timer)
{
	nyx_task_t *task = lv_timer_get_user_data(timer);

	task->last_run = lv_tick_get();

	bool once = task->once;
	void (*cb)(void *param) = task->cb;
	void *param = task->param;

	if (once)
		free(task);

	cb(param);
}

lv_timer_t *nyx_task_create(void (*cb)(void *param), u32 period, void *param)
{
	nyx_task_t *task = zalloc(sizeof(nyx_task_t));
	task->cb = cb;
	task->param = param;
	task->period = period;
	task->last_run = lv_tick_get();

	return lv_timer_create(_task_run, period, task);
}

void nyx_task_once(void (*cb)(void *param), void *param)
{
	lv_timer_t *timer = nyx_task_create(cb, 0, param);
	nyx_task_t *task = lv_timer_get_user_data(timer);

	task->once = true;
	lv_timer_set_repeat_count(timer, 1);
	lv_timer_ready(timer);
}

void nyx_task_del(lv_timer_t *timer)
{
	if (!timer)
		return;

	free(lv_timer_get_user_data(timer));
	lv_timer_delete(timer);
}

static lv_obj_t *fading[8];

static void _fade_exec(void *obj, int32_t opa)
{
	lv_obj_set_style_opa(obj, opa, 0);
}

static void _fade_done(lv_anim_t *anim)
{
	lv_obj_t *obj = lv_anim_get_user_data(anim);

	for (u32 i = 0; i < ARRAY_SIZE(fading); i++)
		if (fading[i] == obj)
			fading[i] = NULL;
}

static void _fade_in(lv_obj_t *obj)
{
	if (nyx_reduce_motion)
	{
		lv_obj_set_style_opa(obj, LV_OPA_COVER, 0);
		return;
	}

	u32 slot = 0;
	for (; slot < ARRAY_SIZE(fading) - 1; slot++)
		if (!fading[slot])
			break;
	fading[slot] = obj;

	lv_anim_t anim;
	lv_anim_init(&anim);
	lv_anim_set_var(&anim, obj);
	lv_anim_set_user_data(&anim, obj);
	lv_anim_set_values(&anim, LV_OPA_TRANSP, LV_OPA_COVER);
	lv_anim_set_duration(&anim, NYX_FADE_TIME);
	lv_anim_set_exec_cb(&anim, _fade_exec);
	lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
	lv_anim_set_deleted_cb(&anim, _fade_done);
	lv_obj_set_style_opa(obj, LV_OPA_TRANSP, 0);
	lv_anim_start(&anim);
}

// Show the final state of anything still fading in, the caller is about to block
static void _fade_finish()
{
	for (u32 i = 0; i < ARRAY_SIZE(fading); i++)
	{
		lv_obj_t *obj = fading[i];
		if (!obj)
			continue;

		fading[i] = NULL;
		lv_anim_delete(obj, _fade_exec);
		lv_obj_set_style_opa(obj, LV_OPA_COVER, 0);
	}
}

static void _action_event(lv_event_t *e)
{
	nyx_action_t action = lv_event_get_user_data(e);

	action(lv_event_get_current_target_obj(e));
}

void nyx_obj_set_action(lv_obj_t *obj, nyx_action_t action)
{
	lv_obj_remove_event_cb(obj, _action_event);
	if (action)
		lv_obj_add_event_cb(obj, _action_event, LV_EVENT_CLICKED, action);
}

static void _long_action_event(lv_event_t *e)
{
	nyx_action_t action = lv_event_get_user_data(e);

	action(lv_event_get_current_target_obj(e));
}

static void _change_action_event(lv_event_t *e)
{
	nyx_action_t action = lv_event_get_user_data(e);

	action(lv_event_get_current_target_obj(e));
}

void nyx_obj_set_change_action(lv_obj_t *obj, nyx_action_t action)
{
	lv_obj_remove_event_cb(obj, _change_action_event);
	if (action)
		lv_obj_add_event_cb(obj, _change_action_event, LV_EVENT_VALUE_CHANGED, action);
}

void nyx_obj_set_long_action(lv_obj_t *obj, nyx_action_t action)
{
	nyx_action_t click_action = nyx_obj_get_action(obj);

	lv_obj_remove_event_cb(obj, _action_event);
	if (click_action)
		lv_obj_add_event_cb(obj, _action_event, LV_EVENT_SHORT_CLICKED, click_action);

	lv_obj_add_event_cb(obj, _long_action_event, LV_EVENT_LONG_PRESSED, action);
}

void nyx_btn_bg_transp(lv_obj_t *btn)
{
	if (!hekate_bg)
		return;

	lv_obj_add_style(btn, &nyx_st.transp_btn, 0);
	lv_obj_add_style(btn, &nyx_st.transp_btn_pr, LV_STATE_PRESSED);
}

void nyx_btn_set_primary(lv_obj_t *btn)
{
	lv_obj_set_style_bg_color(btn, nyx_pal.accent, 0);
	lv_obj_set_style_bg_color(btn, nyx_pal.accent_dark, LV_STATE_PRESSED);
	lv_obj_set_style_text_color(btn, lv_color_black(), 0);
}

nyx_action_t nyx_obj_get_action(lv_obj_t *obj)
{
	u32 cnt = lv_obj_get_event_count(obj);
	for (u32 i = 0; i < cnt; i++)
	{
		lv_event_dsc_t *dsc = lv_obj_get_event_dsc(obj, i);
		if (lv_event_dsc_get_cb(dsc) == _action_event)
			return lv_event_dsc_get_user_data(dsc);
	}

	return NULL;
}

void nyx_obj_set_idx(lv_obj_t *obj, u32 idx)
{
	lv_obj_set_user_data(obj, (void *)(uptr)idx);
}

u32 nyx_obj_get_idx(lv_obj_t *obj)
{
	return (u32)(uptr)lv_obj_get_user_data(obj);
}

lv_obj_t *nyx_label_create(lv_obj_t *parent, const char *text)
{
	lv_obj_t *label = lv_label_create(parent);
	lv_label_set_recolor(label, true);
	if (text)
		lv_label_set_text(label, text);

	return label;
}

lv_obj_t *nyx_cont_create(lv_obj_t *parent)
{
	lv_obj_t *cont = lv_obj_create(parent);
	lv_obj_set_scrollable(cont, false);
	lv_obj_set_size(cont, LV_SIZE_CONTENT, LV_SIZE_CONTENT);

	return cont;
}

lv_obj_t *nyx_line_create(lv_obj_t *parent, int32_t width, int32_t height)
{
	lv_obj_t *line = lv_obj_create(parent);
	lv_obj_set_scrollable(line, false);
	lv_obj_set_clickable(line, false);
	lv_obj_set_size(line, width, height);
	lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
	lv_obj_set_style_bg_color(line, nyx_pal.line, 0);

	return line;
}

lv_obj_t *nyx_btn_create(lv_obj_t *parent, const char *text, nyx_action_t action)
{
	lv_obj_t *btn = lv_button_create(parent);
	lv_obj_t *label = nyx_label_create(btn, text);
	lv_obj_center(label);

	nyx_obj_set_action(btn, action);

	return btn;
}

lv_obj_t *nyx_btn_get_label(lv_obj_t *btn)
{
	return lv_obj_get_child(btn, 0);
}

// Joins the line breaks that are inside a sentence
static void _hint_reflow(char *text)
{
	for (char *p = strchr(text, '\n'); p; p = strchr(p + 1, '\n'))
	{
		if (!p[1])
		{
			*p = 0;
			break;
		}

		char *prev = p;
		while (prev > text && (prev[-1] == '#' || prev[-1] == ' '))
			prev--;
		char last = prev > text ? prev[-1] : '\n';

		char *next = p + 1;
		if (*next == '#' && next[1] != '#' && strlen(next) > 8)
			next += 8;
		while (*next == '#' || *next == ' ')
			next++;

		char *eol = strchr(next, '\n');
		char *colon = strchr(next, ':');
		bool kv_line = colon && (!eol || colon < eol);

		if ((*next >= 'a' && *next <= 'z') || last == ',' || (last >= 'a' && last <= 'z' && !kv_line))
			*p = ' ';
	}
}

lv_obj_t *nyx_hint_create(lv_obj_t *parent, const char *text)
{
	lv_obj_t *label = nyx_label_create(parent, NULL);
	lv_obj_add_style(label, &nyx_st.hint, 0);

	if (lv_obj_get_style_flex_flow(parent, 0) == LV_FLEX_FLOW_ROW)
	{
		lv_obj_set_width(label, 0);
		lv_obj_set_flex_grow(label, 1);
	}
	else
		lv_obj_set_width(label, LV_PCT(100));

	if (text)
	{
		char *buf = malloc(strlen(text) + 1);
		strcpy(buf, text);
		_hint_reflow(buf);
		lv_label_set_text(label, buf);
		free(buf);
	}

	return label;
}

lv_obj_t *nyx_section_create(lv_obj_t *parent, const char *title, int32_t width)
{
	lv_obj_t *section = lv_obj_create(parent);
	lv_obj_set_scrollable(section, false);
	lv_obj_set_size(section, width, LV_SIZE_CONTENT);
	lv_obj_set_flex_flow(section, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_style_pad_row(section, LV_DPI / 7, 0);

	if (title)
	{
		nyx_label_create(section, title);
		lv_obj_t *line = nyx_line_create(section, LV_PCT(100), 1);
		lv_obj_set_style_margin_bottom(line, LV_DPI / 10, 0);
	}

	return section;
}

void nyx_bar_set_colors(lv_obj_t *bar, lv_color_t bg, lv_color_t ind)
{
	lv_obj_set_style_bg_color(bar, bg, LV_PART_MAIN);
	lv_obj_set_style_bg_color(bar, ind, LV_PART_INDICATOR);
}

lv_obj_t *nyx_list_create(lv_obj_t *parent)
{
	lv_obj_t *list = lv_obj_create(parent);
	lv_obj_add_style(list, &nyx_st.list, 0);
	lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_scroll_dir(list, LV_DIR_VER);

	return list;
}

lv_obj_t *nyx_list_add(lv_obj_t *list, const char *symbol, const char *text, nyx_action_t action)
{
	lv_obj_t *btn = lv_button_create(list);
	lv_obj_add_style(btn, &nyx_st.list_btn, 0);
	lv_obj_add_style(btn, &nyx_st.list_btn_pr, LV_STATE_PRESSED);
	lv_obj_add_style(btn, &nyx_st.list_btn_chk, LV_STATE_CHECKED);
	lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
	lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

	if (symbol)
		lv_label_set_text(lv_label_create(btn), symbol);

	lv_obj_t *label = nyx_label_create(btn, text);
	lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
	lv_obj_set_flex_grow(label, 1);

	nyx_obj_set_action(btn, action);

	return btn;
}

const char *nyx_list_get_btn_text(lv_obj_t *btn)
{
	return lv_label_get_text(lv_obj_get_child(btn, -1));
}

static void _mbox_btn_event(lv_event_t *e)
{
	lv_obj_t *btn = lv_event_get_current_target_obj(e);
	lv_obj_t *mbox = nyx_mbox_from_obj(btn);
	nyx_mbox_action_t action = lv_event_get_user_data(e);

	if (action)
		action(mbox, nyx_obj_get_idx(btn));
	else
		nyx_mbox_close(mbox);
}

lv_obj_t *nyx_mbox_from_obj(lv_obj_t *obj)
{
	while (obj && !lv_obj_check_type(obj, &lv_msgbox_class))
		obj = lv_obj_get_parent(obj);

	return obj;
}

lv_obj_t *nyx_mbox_get_content(lv_obj_t *mbox)
{
	return lv_msgbox_get_content(mbox);
}

lv_obj_t *nyx_mbox_get_label(lv_obj_t *mbox)
{
	lv_obj_t *child = lv_obj_get_child(lv_msgbox_get_content(mbox), 0);
	if (child && lv_obj_check_type(child, &lv_label_class))
		return child;

	return NULL;
}

// Moves a leading "#RRGGBB Title#" line that is followed by a blank line into the box header
static const char *_mbox_split_title(lv_obj_t *mbox, const char *text)
{
	if (!text || text[0] != '#' || strlen(text) < 12 || text[7] != ' ')
		return text;

	const char *end = strchr(text + 8, '#');
	if (!end || end[1] != '\n' || end[2] != '\n' || end - (text + 8) > 60)
		return text;

	char title[64];
	u32 len = end - (text + 8);
	memcpy(title, text + 8, len);
	title[len] = 0;

	lv_obj_t *lbl = lv_msgbox_add_title(mbox, title);
	lv_obj_set_height(lv_msgbox_get_header(mbox), LV_SIZE_CONTENT);
	char color[7];
	memcpy(color, text + 1, 6);
	color[6] = 0;
	lv_obj_set_style_text_color(lbl, lv_color_hex(strtol(color, NULL, 16)), 0);

	return end + 3;
}

void nyx_mbox_set_text(lv_obj_t *mbox, const char *text)
{
	text = _mbox_split_title(mbox, text);
	lv_obj_t *label = nyx_mbox_get_label(mbox);
	if (!label)
	{
		label = lv_msgbox_add_text(mbox, text);
		lv_label_set_recolor(label, true);
		lv_obj_move_to_index(label, 0);
	}
	else
		lv_label_set_text(label, text);
}

static bool _text_has_any(const char *text, const char * const *words)
{
	for (u32 i = 0; words[i]; i++)
		if (strstr(text, words[i]))
			return true;

	return false;
}

// Destructive choices turn red
static void _mbox_style_btns(lv_obj_t *footer)
{
	static const char * const neutral[] = { "Cancel", "Close", "Do not", "No", NULL };
	static const char * const danger[]  = { "Power Off", "Format", "Flash", "Wipe", "Delete", "Erase", "Start", "Fix RAW", "Discard", NULL };

	lv_obj_t *primary = NULL;
	u32 choices = 0;

	for (u32 i = 0; footer && i < lv_obj_get_child_count(footer); i++)
	{
		lv_obj_t *btn = lv_obj_get_child(footer, i);
		const char *text = lv_label_get_text(lv_obj_get_child(btn, 0));

		if (_text_has_any(text, neutral))
			continue;

		if (_text_has_any(text, danger))
		{
			lv_obj_set_style_bg_color(btn, COLOR_DANGER, 0);
			lv_obj_set_style_bg_color(btn, COLOR_DANGER_PR, LV_STATE_PRESSED);
			lv_obj_set_style_text_color(btn, lv_color_white(), 0);
			choices += 2;
			continue;
		}

		primary = btn;
		choices++;
	}

	if (choices == 1 && primary)
		nyx_btn_set_primary(primary);
}

void nyx_mbox_add_btns(lv_obj_t *mbox, const char * const *btn_map, nyx_mbox_action_t action)
{
	lv_obj_t *footer = lv_msgbox_get_footer(mbox);
	if (footer)
		lv_obj_clean(footer);

	for (u32 i = 0; btn_map[i][0]; i++)
	{
		const char *txt = btn_map[i];
		u8 ctrl = 0;

		if (((u8)txt[0] & 0xC0) == 0x80)
		{
			ctrl = txt[0];
			txt++;
		}

		if ((ctrl & 0x08) || !txt[0])
			continue;

		lv_obj_t *btn = lv_msgbox_add_footer_button(mbox, txt);
		nyx_obj_set_idx(btn, i);
		lv_obj_add_event_cb(btn, _mbox_btn_event, LV_EVENT_CLICKED, action);

		if (ctrl & 0x20)
			lv_obj_set_disabled(btn, true);
	}

	_mbox_style_btns(footer ? footer : lv_msgbox_get_footer(mbox));
}

lv_obj_t *nyx_mbox_create(const char *text, const char * const *btn_map, nyx_mbox_action_t action, int32_t width)
{
	lv_obj_t *mbox = lv_msgbox_create(NULL);
	lv_obj_set_width(mbox, width);

	lv_obj_t *content = lv_msgbox_get_content(mbox);
	lv_obj_set_flex_align(content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

	if (text)
		nyx_mbox_set_text(mbox, text);

	if (btn_map)
		nyx_mbox_add_btns(mbox, btn_map, action);

	_fade_in(lv_obj_get_parent(mbox));

	return mbox;
}

// Shows a message if the eMMC is used in place of an SD card.
bool nyx_sd_is_missing()
{
	if (!sd_is_on_emmc())
		return false;

	static const char * const mbox_btn_map[] = { "\251", "\222OK", "\251", "" };
	nyx_mbox_create("#FF8000 No SD card#\n\nThis is not available when booted from eMMC.", mbox_btn_map, NULL, LV_HOR_RES / 9 * 5);

	return true;
}

void nyx_mbox_close(lv_obj_t *mbox)
{
	lv_msgbox_close(mbox);
}

lv_result_t nyx_mbox_close_action(lv_obj_t *mbox, u32 btn_idx)
{
	nyx_mbox_close(mbox);

	return LV_RESULT_INVALID;
}

void nyx_mbox_auto_close(lv_obj_t *mbox, u32 delay_ms)
{
	lv_obj_t *parent = lv_obj_get_parent(mbox);

	if (lv_obj_check_type(parent, &lv_msgbox_backdrop_class))
		lv_obj_delete_delayed(parent, delay_ms);
	else
		lv_obj_delete_delayed(mbox, delay_ms);
}

static void _toast_opa(void *obj, int32_t v)
{
	lv_obj_set_style_opa(obj, v, 0);
}

static void _toast_done(lv_anim_t *a)
{
	lv_obj_delete(a->var);
}

lv_obj_t *nyx_toast(const char *text)
{
	lv_obj_t *toast = lv_obj_create(lv_layer_top());
	lv_obj_set_clickable(toast, false);
	lv_obj_set_scrollable(toast, false);
	lv_obj_set_size(toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
	lv_obj_set_style_bg_opa(toast, LV_OPA_COVER, 0);
	lv_obj_set_style_bg_color(toast, nyx_pal.bg_lighter, 0);
	lv_obj_set_style_radius(toast, nyx_corners ? nyx_radius(16) : LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_pad_hor(toast, LV_DPI / 4, 0);
	lv_obj_set_style_pad_ver(toast, LV_DPI / 8, 0);
	lv_obj_set_style_shadow_width(toast, 24, 0);
	lv_obj_set_style_shadow_opa(toast, LV_OPA_60, 0);
	lv_obj_set_style_opa(toast, LV_OPA_TRANSP, 0);
	lv_obj_align(toast, LV_ALIGN_BOTTOM_MID, 0, -(LV_VER_RES - NYX_WIN_HEIGHT) - NYX_FOOTER_HEIGHT - LV_DPI / 6);

	nyx_label_create(toast, text);

	if (nyx_reduce_motion)
	{
		lv_obj_set_style_opa(toast, LV_OPA_COVER, 0);
		lv_obj_delete_delayed(toast, 2500);
		return toast;
	}

	lv_anim_t a;
	lv_anim_init(&a);
	lv_anim_set_var(&a, toast);
	lv_anim_set_values(&a, LV_OPA_TRANSP, LV_OPA_COVER);
	lv_anim_set_duration(&a, 200);
	lv_anim_set_reverse_delay(&a, 2200);
	lv_anim_set_reverse_duration(&a, 300);
	lv_anim_set_exec_cb(&a, _toast_opa);
	lv_anim_set_completed_cb(&a, _toast_done);
	lv_anim_start(&a);

	return toast;
}

static lv_obj_t *_nyx_notify_create(const char *text)
{
	lv_obj_t *mbox = lv_msgbox_create(lv_layer_top());
	lv_obj_set_width(mbox, LV_DPI * 4);
	lv_obj_align(mbox, LV_ALIGN_TOP_LEFT, 0, 0);
	nyx_mbox_set_text(mbox, text);

	return mbox;
}

static void _nyx_disp_init()
{
	vic_sfc.src_buf  = (u32)(uptr)fb_front;
	vic_sfc.dst_buf  = NYX_FB_ADDRESS;
	vic_sfc.width    = 1280;
	vic_sfc.height   = 720;
	vic_sfc.pix_fmt  = VIC_PIX_FORMAT_X8R8G8B8;
	vic_sfc.rotation = VIC_ROTATION_270;

	// Set hardware rotation via VIC.
	vic_init();
	vic_set_surface(&vic_sfc);

	// Turn off backlight to hide the transition.
	display_backlight_brightness(0, 1000);

	// Rotate and copy the first frame.
	vic_compose();
	vic_wait_idle();

	// Switch to new window configuration.
	display_init_window_a_pitch_vic();

	// Enable logging on window D.
	display_init_window_d_console();

	// Switch back the backlight.
	display_backlight_brightness(h_cfg.backlight - 20, 1000);
}

static void _disp_flush(lv_display_t *disp, const lv_area_t *area, u8 *px_map)
{
	static u32 fb_back = NYX_FB3_ADDRESS;

	if (!lv_display_flush_is_last(disp))
		goto out;

	fb_front = px_map;
	usb_hekate_set_screen(fb_front);

	if (!disp_init_done)
	{
		disp_init_done = true;
		_nyx_disp_init();
		goto out;
	}

	vic_sfc.src_buf = (u32)(uptr)fb_front;
	vic_sfc.dst_buf = fb_back;
	vic_set_surface(&vic_sfc);
	vic_compose();
	vic_wait_idle();
	display_flip_framebuffer(WINDOW_A, (void *)(uptr)fb_back);

	fb_back = fb_back == NYX_FB3_ADDRESS ? NYX_FB_ADDRESS : NYX_FB3_ADDRESS;

	dp_set_framebuffer(fb_front);

out:
	lv_display_flush_ready(disp);
}

static void _save_log_to_bmp(char *fname)
{
	u32 *fb_ptr = (u32 *)LOG_FB_ADDRESS;

	// Check if there's log written.
	bool log_changed = false;
	for (u32 i = 0; i < 0xCD000; i++)
	{
		if (fb_ptr[i] != 0)
		{
			log_changed = true;
			break;
		}
	}

	if (!log_changed)
		return;

	const u32 file_size = LOG_FB_SZ + 0x36;
	u8 *bitmap = malloc(file_size);

	// Reconstruct FB for bottom-top, landscape bmp. Rotation: 656x1280 -> 1280x656.
	u32 *fb = malloc(LOG_FB_SZ);
	for (int x = 1279; x > - 1; x--)
	{
		for (int y = 655; y > -1; y--)
			fb[y * 1280 + x] = *fb_ptr++;
	}

	manual_system_maintenance(true);

	memcpy(bitmap + 0x36, fb, LOG_FB_SZ);

	typedef struct _bmp_t
	{
		u16 magic;
		u32 size;
		u32 rsvd;
		u32 data_off;
		u32 hdr_size;
		u32 width;
		u32 height;
		u16 planes;
		u16 pxl_bits;
		u32 comp;
		u32 img_size;
		u32 res_h;
		u32 res_v;
		u64 rsvd2;
	} __attribute__((packed)) bmp_t;

	bmp_t *bmp = (bmp_t *)bitmap;

	bmp->magic    = 0x4D42;
	bmp->size     = file_size;
	bmp->rsvd     = 0;
	bmp->data_off = 0x36;
	bmp->hdr_size = 40;
	bmp->width    = 1280;
	bmp->height   = 656;
	bmp->planes   = 1;
	bmp->pxl_bits = 32;
	bmp->comp     = 0;
	bmp->img_size = LOG_FB_SZ;
	bmp->res_h    = 2834;
	bmp->res_v    = 2834;
	bmp->rsvd2    = 0;

	char path[0x80];
	strcpy(path, "bootloader/screenshots");
	s_printf(path + strlen(path), "/nyx%s_log.bmp", fname);
	sd_save_to_file(bitmap, file_size, path);

	free(bitmap);
	free(fb);
}

static void _save_fb_to_bmp()
{
	// Disallow screenshots if less than 2s passed.
	static u32 timer = 0;
	if (get_tmr_ms() < timer)
		return;

	if (do_auto_reload)
		goto exit;

	const u32 file_size = NYX_FB_SZ + 0x36;
	u8 *bitmap = malloc(file_size);
	u32 *fb = malloc(NYX_FB_SZ);
	u32 *fb_ptr = (u32 *)fb_front;
	u32 line_bytes = 1280 * sizeof(u32);

	// Reconstruct FB for bottom-top, landscape bmp. No rotation.
	for (int y = 719; y > -1; y--)
	{
		for (u32 x = 0; x < 1280; x++)
			fb[y * 1280 + x] = fb_ptr[x] | 0xFF000000;
		fb_ptr += line_bytes / sizeof(u32);
	}

	// Create notification box.
	lv_obj_t *mbox = _nyx_notify_create(SYMBOL_CAMERA"  #FFDD00 Saving screenshot...#");

	// Capture effect.
	display_backlight_brightness(255, 100);
	msleep(150);
	display_backlight_brightness(h_cfg.backlight - 20, 100);

	manual_system_maintenance(true);

	memcpy(bitmap + 0x36, fb, NYX_FB_SZ);

	typedef struct _bmp_t
	{
		u16 magic;
		u32 size;
		u32 rsvd;
		u32 data_off;
		u32 hdr_size;
		u32 width;
		u32 height;
		u16 planes;
		u16 pxl_bits;
		u32 comp;
		u32 img_size;
		u32 res_h;
		u32 res_v;
		u64 rsvd2;
	} __attribute__((packed)) bmp_t;

	bmp_t *bmp = (bmp_t *)bitmap;

	bmp->magic    = 0x4D42;
	bmp->size     = file_size;
	bmp->rsvd     = 0;
	bmp->data_off = 0x36;
	bmp->hdr_size = 40;
	bmp->width    = 1280;
	bmp->height   = 720;
	bmp->planes   = 1;
	bmp->pxl_bits = 32;
	bmp->comp     = 0;
	bmp->img_size = NYX_FB_SZ;
	bmp->res_h    = 2834;
	bmp->res_v    = 2834;
	bmp->rsvd2    = 0;

	sd_mount();

	char path[0x80];

	strcpy(path, "bootloader");
	f_mkdir(path);
	strcat(path, "/screenshots");
	f_mkdir(path);

	// Create date/time name.
	char fname[32];
	rtc_time_t time;
	max77620_rtc_get_time_adjusted(&time);
	s_printf(fname, "%04d%02d%02d_%02d%02d%02d", time.year, time.month, time.day, time.hour, time.min, time.sec);
	s_printf(path + strlen(path), "/nyx%s.bmp", fname);

	// Save screenshot and log.
	int res = sd_save_to_file(bitmap, file_size, path);
	if (!res)
		_save_log_to_bmp(fname);

	sd_unmount();

	free(bitmap);
	free(fb);

	if (!res)
		nyx_mbox_set_text(mbox, SYMBOL_CAMERA"  #96FF00 Screenshot saved!#");
	else
		nyx_mbox_set_text(mbox, SYMBOL_WARNING"  #FFDD00 Screenshot failed!#");
	manual_system_maintenance(true);
	nyx_mbox_auto_close(mbox, 4000);

exit:
	// Set timer to 2s.
	timer = get_tmr_ms() + 2000;
}

static touch_event_t touchpad;
static bool touch_enabled;
static bool console_enabled = false;

static void _fts_touch_read(lv_indev_t *indev, lv_indev_data_t *data)
{
	u32 usb_x, usb_y;
	int usb_touch = usb_hekate_get_touch(&usb_x, &usb_y);
	if (usb_touch >= 0)
	{
		data->point.x = usb_x;
		data->point.y = usb_y;
		data->state = usb_touch ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
		return;
	}

	if (!touch_enabled)
		return;

	int res = touch_poll(&touchpad);

	// Take a screenshot if 3rd finger.
	if (touchpad.finger > 2)
	{
		_save_fb_to_bmp();

		data->state = LV_INDEV_STATE_RELEASED;
		return;
	}

	if (console_enabled)
	{
		// If no event, keep last debug message.
		if (res)
			return;

		// Print input debugging in console.
		gfx_con_getpos(&gfx_con.savedx, &gfx_con.savedy, &gfx_con.savedcol);
		gfx_con_setpos(32, 638, GFX_COL_AUTO);
		gfx_con.fntsz = 8;
		gfx_printf("x: %4d, y: %4d | z: %3d | ", touchpad.x, touchpad.y, touchpad.z);
		gfx_printf("0: %02X, 1: %02X, 2: %02X, ", touchpad.raw[0], touchpad.raw[1], touchpad.raw[2]);
		gfx_printf("3: %02X, 4: %02X, 5: %02X, 6: %02X",
			touchpad.raw[3], touchpad.raw[4], touchpad.raw[5], touchpad.raw[6]);
		gfx_con_setpos(gfx_con.savedx, gfx_con.savedy, gfx_con.savedcol);
		gfx_con.fntsz = 16;

		return;
	}

	// Always set touch points.
	data->point.x = touchpad.x;
	data->point.y = touchpad.y;

	// Decide touch enable.
	if (touchpad.touch)
	{
		_nav_stop();
		data->state = LV_INDEV_STATE_PRESSED;
	}
	else
		data->state = LV_INDEV_STATE_RELEASED;
}

static lv_obj_t *main_tv;
static u32 scr_base_children;

/// Switches tabs and tells tab change listeners
static void _tab_set(u32 idx)
{
	if (lv_tabview_get_tab_active(main_tv) == idx)
		return;

	lv_tabview_set_active(main_tv, idx, LV_ANIM_OFF);
	lv_obj_send_event(main_tv, LV_EVENT_VALUE_CHANGED, NULL);
}

/// Topmost window or message box over the tabs, skipping dropdown lists
static lv_obj_t *_top_cover(lv_obj_t *scr)
{
	for (int32_t i = (int32_t)lv_obj_get_child_count(scr) - 1; i >= (int32_t)scr_base_children; i--)
	{
		lv_obj_t *obj = lv_obj_get_child(scr, i);
		if (!lv_obj_check_type(obj, &lv_dropdownlist_class))
			return obj;
	}

	return NULL;
}

// L and R step through the tabs while nothing covers them, Home closes the open windows and shows Home
static void _jc_shortcuts(u32 buttons)
{
	static bool l_prev, r_prev, home_prev;
	jc_gamepad_rpt_t pad = { .buttons = buttons };
	bool l_edge = pad.l && !l_prev;
	bool r_edge = pad.r && !r_prev;
	bool home_edge = pad.home && !home_prev;
	l_prev = pad.l;
	r_prev = pad.r;
	home_prev = pad.home;

	if (!main_tv)
		return;

	lv_obj_t *scr = lv_screen_active();

	if (home_edge)
	{
		lv_obj_t *win;
		for (u32 i = 0; i < 8 && (win = _top_cover(scr)); i++)
		{
			lv_obj_t *btn = _obj_is_win(win) ? lv_obj_get_user_data(win) : NULL;
			nyx_action_t action = btn ? nyx_obj_get_action(btn) : NULL;
			if (!action)
				break;

			action(btn);
		}
		close_btn = NULL;

		if (!_top_cover(scr))
			_tab_set(1);

		return;
	}

	if ((!l_edge && !r_edge) || _top_cover(scr))
		return;

	u32 cur = lv_tabview_get_tab_active(main_tv);
	if (l_edge && cur > 0)
		_tab_set(cur - 1);
	else if (r_edge && cur + 1 < lv_tabview_get_tab_count(main_tv))
		_tab_set(cur + 1);
}

// Close button of the topmost window, none while a message box is up or the button is disabled
static lv_obj_t *_win_top_close_btn()
{
	lv_obj_t *top = lv_layer_top();
	for (u32 i = 0; i < lv_obj_get_child_count(top); i++)
		if (lv_obj_check_type(lv_obj_get_child(top, i), &lv_msgbox_backdrop_class))
			return NULL;

	lv_obj_t *scr = lv_screen_active();
	for (s32 i = (s32)lv_obj_get_child_count(scr) - 1; i >= 0; i--)
	{
		lv_obj_t *win = lv_obj_get_child(scr, i);
		if (!_obj_is_win(win))
			continue;

		lv_obj_t *btn = lv_obj_get_user_data(win);
		return btn && !lv_obj_has_state(btn, LV_STATE_DISABLED) ? btn : NULL;
	}

	return NULL;
}

static lv_group_t *nav_group;
static u32 nav_buttons;
static bool nav_active;

static bool _nav_focusable(lv_obj_t *obj)
{
	if (!lv_obj_is_clickable(obj) || lv_obj_has_state(obj, LV_STATE_DISABLED))
		return false;

	static const lv_obj_class_t *classes[] = {
		&lv_button_class, &lv_slider_class, &lv_dropdown_class, &lv_roller_class,
		&lv_checkbox_class, &lv_switch_class, &lv_textarea_class
	};

	for (u32 i = 0; i < ARRAY_SIZE(classes); i++)
		if (lv_obj_check_type(obj, classes[i]))
			return true;

	return false;
}

static void _nav_collect(lv_obj_t *obj)
{
	if (lv_obj_is_hidden(obj))
		return;

	if (_nav_focusable(obj))
	{
		bool first = !lv_group_get_obj_count(nav_group);
		bool scroll = lv_obj_is_scroll_on_focus(obj);
		if (first)
			lv_obj_set_scroll_on_focus(obj, false);
		lv_group_add_obj(nav_group, obj);
		if (first && scroll)
			lv_obj_set_scroll_on_focus(obj, true);
		return;
	}

	for (u32 i = 0; i < lv_obj_get_child_count(obj); i++)
		_nav_collect(lv_obj_get_child(obj, i));
}

static lv_obj_t *_nav_context()
{
	lv_obj_t *top = lv_layer_top();
	for (s32 i = (s32)lv_obj_get_child_count(top) - 1; i >= 0; i--)
		if (lv_obj_check_type(lv_obj_get_child(top, i), &lv_msgbox_backdrop_class))
			return lv_obj_get_child(top, i);

	lv_obj_t *scr = lv_screen_active();
	for (s32 i = (s32)lv_obj_get_child_count(scr) - 1; i >= 0; i--)
		if (_obj_is_win(lv_obj_get_child(scr, i)))
			return lv_obj_get_child(scr, i);

	return main_tv;
}

/// True when an object is an item of a nav list
static bool _nav_in_list(lv_obj_t *obj)
{
	lv_obj_t *list = lv_obj_get_parent(obj);

	return list && lv_obj_check_type(list, &lv_obj_class) && lv_obj_get_user_flag(list, NYX_UFLAG_NAV_LIST);
}

/// The checked item of the nav list obj is in when focus comes from outside the list, else obj
static lv_obj_t *_nav_list_entry(lv_obj_t *from, lv_obj_t *obj)
{
	if (!_nav_in_list(obj) || (from && lv_obj_get_parent(from) == lv_obj_get_parent(obj)))
		return obj;

	lv_obj_t *list = lv_obj_get_parent(obj);
	for (u32 i = 0; i < lv_obj_get_child_count(list); i++)
	{
		lv_obj_t *item = lv_obj_get_child(list, i);
		if (lv_obj_is_checked(item) && lv_obj_get_group(item) == nav_group)
			return item;
	}

	return obj;
}

void nyx_nav_list_set(lv_obj_t *list)
{
	lv_obj_set_user_flag(list, NYX_UFLAG_NAV_LIST, true);
}

static void _nav_focus_cb(lv_group_t *group)
{
	lv_obj_t *obj = lv_group_get_focused(group);
	if (!obj)
		return;

	if (_nav_in_list(obj) && !lv_obj_is_checked(obj))
		lv_obj_send_event(obj, LV_EVENT_CLICKED, NULL);

	lv_obj_scroll_to_view_recursive(obj, nyx_reduce_motion ? LV_ANIM_OFF : LV_ANIM_ON);
}

// Fills the focus group with what is on top: a message box, the top window or the active tab
static void _nav_rebuild()
{
	lv_obj_t *focused = lv_group_get_focused(nav_group);
	lv_obj_t *ctx = _nav_context();

	lv_group_set_focus_cb(nav_group, NULL);
	lv_group_remove_all_objs(nav_group);

	if (ctx != main_tv)
		_nav_collect(ctx);
	else if (main_tv)
	{
		_nav_collect(lv_obj_get_child(lv_tabview_get_content(main_tv), lv_tabview_get_tab_active(main_tv)));
	}

	if (focused && lv_obj_get_group(focused) == nav_group)
		lv_group_focus_obj(focused);
	else if (ctx && lv_obj_check_type(ctx, &lv_msgbox_backdrop_class))
		lv_group_focus_prev(nav_group);

	lv_obj_t *now = lv_group_get_focused(nav_group);
	if (now && now != focused)
		lv_group_focus_obj(_nav_list_entry(NULL, now));

	lv_group_set_focus_cb(nav_group, _nav_focus_cb);
	if (lv_group_get_focused(nav_group) != focused)
		_nav_focus_cb(nav_group);
}

static void _nav_stop()
{
	if (!nav_active)
		return;

	nav_active = false;
	lv_obj_t *obj = lv_group_get_focused(nav_group);
	if (obj)
		lv_obj_remove_state(obj, LV_STATE_FOCUS_KEY);
}

/// Nav directions for _nav_spatial
enum { NAV_UP, NAV_DOWN, NAV_LEFT, NAV_RIGHT };

/// Gap between two ranges, 0 when they overlap
static s32 _nav_gap(s32 a1, s32 a2, s32 b1, s32 b2)
{
	if (b1 > a2)
		return b1 - a2;
	if (a1 > b2)
		return a1 - b2;
	return 0;
}

/// True when an object sits in a window footer
static bool _nav_in_footer(lv_obj_t *obj)
{
	for (; obj; obj = lv_obj_get_parent(obj))
		if (lv_obj_check_type(obj, &lv_obj_class) && lv_obj_get_user_flag(obj, NYX_UFLAG_FOOTER))
			return true;

	return false;
}

/// Focuses the nearest object of the nav group in a direction, keeps focus when there is none
static void _nav_spatial(u32 dir)
{
	lv_obj_t *cur = lv_group_get_focused(nav_group);
	if (!cur)
	{
		lv_group_focus_next(nav_group);
		return;
	}

	lv_area_t a;
	lv_obj_get_coords(cur, &a);
	s32 acx = (a.x1 + a.x2) / 2;
	s32 acy = (a.y1 + a.y2) / 2;

	bool cur_footer = _nav_in_footer(cur);
	lv_obj_t *best = NULL;
	s32 best_score = 0x7FFFFFFF;
	u32 count = lv_group_get_obj_count(nav_group);
	for (u32 i = 0; i < count; i++)
	{
		lv_obj_t *obj = lv_group_get_obj_by_index(nav_group, i);
		if (obj == cur || lv_obj_has_state(obj, LV_STATE_DISABLED))
			continue;

		bool vertical = dir == NAV_UP || dir == NAV_DOWN;
		if (vertical && _nav_in_list(obj) && lv_obj_get_parent(obj) != lv_obj_get_parent(cur))
			continue;

		lv_area_t b;
		lv_obj_get_coords(obj, &b);
		s32 bcx = (b.x1 + b.x2) / 2;
		s32 bcy = (b.y1 + b.y2) / 2;

		s32 axis, perp;
		bool in_beam;
		if (vertical)
		{
			if ((dir == NAV_DOWN && bcy <= a.y2) || (dir == NAV_UP && bcy >= a.y1))
				continue;
			axis = _nav_gap(a.y1, a.y2, b.y1, b.y2);
			perp = _nav_gap(a.x1, a.x2, b.x1, b.x2);
			in_beam = !perp;
			if (!perp)
				perp = LV_ABS(bcx - acx) / 8;
		}
		else
		{
			if ((dir == NAV_RIGHT && bcx <= a.x2) || (dir == NAV_LEFT && bcx >= a.x1))
				continue;
			axis = _nav_gap(a.x1, a.x2, b.x1, b.x2);
			perp = _nav_gap(a.y1, a.y2, b.y1, b.y2);
			in_beam = !perp;
			if (!perp)
				perp = LV_ABS(bcy - acy) / 8;
		}

		s32 score = axis + perp * 4 + (in_beam ? 0 : 0x10000);
		if (!cur_footer && _nav_in_footer(obj))
			score += 0x1000000;
		else if (cur_footer && !lv_obj_is_visible(obj))
			score += 0x1000000;
		if (score < best_score)
		{
			best_score = score;
			best = obj;
		}
	}

	if (best)
		lv_group_focus_obj(_nav_list_entry(cur, best));
}

static void _jc_nav_read(lv_indev_t *indev, lv_indev_data_t *data)
{
	static u32 last_buttons;
	static u32 last_key;
	static u32 repeat_ms;

	jc_gamepad_rpt_t pad = { .buttons = nav_buttons };
	u32 pressed = nav_buttons & ~last_buttons;
	last_buttons = nav_buttons;

	data->state = LV_INDEV_STATE_RELEASED;
	data->key = last_key;

	static lv_obj_t *last_ctx;
	static u32 last_tab;
	lv_obj_t *ctx = _nav_context();
	u32 tab = main_tv ? lv_tabview_get_tab_active(main_tv) : 0;
	if (nav_active && (ctx != last_ctx || tab != last_tab))
	{
		_nav_rebuild();
		lv_obj_t *obj = lv_group_get_focused(nav_group);
		if (obj)
			lv_obj_add_state(obj, LV_STATE_FOCUS_KEY);
	}
	last_ctx = ctx;
	last_tab = tab;

	if (n_cfg.jc_force_right || !(pad.up || pad.down || pad.left || pad.right || (nav_active && pad.a)))
		return;

	if (pressed)
	{
		_nav_rebuild();

		if (!nav_active)
		{
			nav_active = true;
			jc_drv_ctx.cursor_hidden = true;
			lv_obj_set_hidden(jc_drv_ctx.cursor, true);

			lv_obj_t *obj = lv_group_get_focused(nav_group);
			if (obj)
			{
				lv_obj_add_state(obj, LV_STATE_FOCUS_KEY);
				lv_obj_scroll_to_view_recursive(obj, nyx_reduce_motion ? LV_ANIM_OFF : LV_ANIM_ON);
			}

			last_buttons = ~0u;
			repeat_ms = get_tmr_ms() + 400;
			return;
		}
	}

	lv_obj_t *obj = lv_group_get_focused(nav_group);
	bool vertical_keys = obj && (lv_obj_check_type(obj, &lv_roller_class) ||
		(lv_obj_check_type(obj, &lv_dropdown_class) && lv_dropdown_is_open(obj)));
	bool horizontal_keys = obj && lv_obj_check_type(obj, &lv_slider_class);

	bool dir_vertical = pad.up || pad.down;
	if (!pad.a && !(dir_vertical && vertical_keys) && !(!dir_vertical && horizontal_keys))
	{
		u32 now = get_tmr_ms();
		if (pressed)
			repeat_ms = now + 400;
		else if ((s32)(now - repeat_ms) >= 0)
			repeat_ms = now + 120;
		else
			return;

		_nav_spatial(pad.up ? NAV_UP : pad.down ? NAV_DOWN : pad.left ? NAV_LEFT : NAV_RIGHT);
		return;
	}

	if (pad.a)
		last_key = LV_KEY_ENTER;
	else if (pad.up)
		last_key = LV_KEY_UP;
	else if (pad.down)
		last_key = LV_KEY_DOWN;
	else if (pad.left)
		last_key = LV_KEY_LEFT;
	else
		last_key = LV_KEY_RIGHT;

	data->key = last_key;
	data->state = LV_INDEV_STATE_PRESSED;
}

static void _jc_virt_mouse_read(lv_indev_t *indev, lv_indev_data_t *data)
{
	// Poll Joy-Con.
	jc_gamepad_rpt_t *jc_pad = joycon_poll();

	if (nyx_pad_test_active)
	{
		nav_buttons = 0;
		data->state = LV_INDEV_STATE_RELEASED;
		return;
	}

	if (!jc_pad)
	{
		nav_buttons = usb_hekate_get_pad();
		_jc_shortcuts(nav_buttons);
		data->state = LV_INDEV_STATE_RELEASED;
		return;
	}

	_jc_shortcuts(jc_pad->buttons | usb_hekate_get_pad());
	nav_buttons = jc_pad->buttons | usb_hekate_get_pad();

	// Take a screenshot if Capture button is pressed.
	if (jc_pad->cap)
	{
		_save_fb_to_bmp();

		data->state = LV_INDEV_STATE_RELEASED;
		return;
	}

	// Calibrate left stick.
	if (jc_drv_ctx.calibration_step != JC_CAL_MAX_STEPS)
	{
		if (n_cfg.jc_force_right)
		{
			if (jc_pad->conn_r
				&& jc_pad->rstick_x > 0x400 && jc_pad->rstick_y > 0x400
				&& jc_pad->rstick_x < 0xC00 && jc_pad->rstick_y < 0xC00)
			{
				jc_drv_ctx.calibration_step++;
				jc_drv_ctx.cx_max = jc_pad->rstick_x + 0x96;
				jc_drv_ctx.cx_min = jc_pad->rstick_x - 0x96;
				jc_drv_ctx.cy_max = jc_pad->rstick_y + 0x96;
				jc_drv_ctx.cy_min = jc_pad->rstick_y - 0x96;
				jc_drv_ctx.cursor_timeout = 0;
			}
		}
		else if (jc_pad->conn_l
			     && jc_pad->lstick_x > 0x400 && jc_pad->lstick_y > 0x400
			     && jc_pad->lstick_x < 0xC00 && jc_pad->lstick_y < 0xC00)
		{
			jc_drv_ctx.calibration_step++;
			jc_drv_ctx.cx_max = jc_pad->lstick_x + 0x96;
			jc_drv_ctx.cx_min = jc_pad->lstick_x - 0x96;
			jc_drv_ctx.cy_max = jc_pad->lstick_y + 0x96;
			jc_drv_ctx.cy_min = jc_pad->lstick_y - 0x96;
			jc_drv_ctx.cursor_timeout = 0;
		}

		if (jc_drv_ctx.calibration_step != JC_CAL_MAX_STEPS)
		{
			if (jc_pad->plus || jc_pad->minus)
				goto handle_console;

			if (console_enabled)
				goto console;

			data->state = LV_INDEV_STATE_RELEASED;

			return;
		}
	}

	// Re-calibrate on disconnection.
	if (n_cfg.jc_force_right && !jc_pad->conn_r)
		jc_drv_ctx.calibration_step = 0;
	else if (!n_cfg.jc_force_right && !jc_pad->conn_l)
		jc_drv_ctx.calibration_step = 0;

	// Set button presses.
	if (jc_pad->a || jc_pad->zl || jc_pad->zr)
		data->state = LV_INDEV_STATE_PRESSED;
	else
		data->state = LV_INDEV_STATE_RELEASED;

	// Enable console.
	if (jc_pad->plus || jc_pad->minus)
	{
handle_console:
		if ((get_tmr_ms() - jc_drv_ctx.console_timeout) > 1000)
		{
			if (!console_enabled)
			{
				display_window_d_console_enable();
				console_enabled = true;
				gfx_con_getpos(&gfx_con.savedx, &gfx_con.savedy, &gfx_con.savedcol);
				gfx_con_setpos(964, 630, GFX_COL_AUTO);
				gfx_printf("Press -/+ to close");
				gfx_con_setpos(gfx_con.savedx, gfx_con.savedy, gfx_con.savedcol);
			}
			else
			{
				display_window_d_console_disable();
				console_enabled = false;
			}

			jc_drv_ctx.console_timeout = get_tmr_ms();
		}

		data->state = LV_INDEV_STATE_RELEASED;

		return;
	}

	if (console_enabled)
	{
console:
		// Print input debugging in console.
		gfx_con_getpos(&gfx_con.savedx, &gfx_con.savedy, &gfx_con.savedcol);
		gfx_con_setpos(32, 630, GFX_COL_AUTO);
		gfx_con.fntsz = 8;
		gfx_printf("x: %4X, y: %4X | rx: %4X, ry: %4X | b: %06X | c: %d (%d), %d (%d)",
			jc_pad->lstick_x, jc_pad->lstick_y, jc_pad->rstick_x, jc_pad->rstick_y,
			jc_pad->buttons, jc_pad->batt_info_l, jc_pad->batt_chrg_l,
			jc_pad->batt_info_r, jc_pad->batt_chrg_r);
		gfx_con_setpos(gfx_con.savedx, gfx_con.savedy, gfx_con.savedcol);
		gfx_con.fntsz = 16;

		data->state = LV_INDEV_STATE_RELEASED;

		return;
	}

	// Calculate new cursor position.
	if (!n_cfg.jc_force_right)
	{
		// Left stick X.
		if (jc_pad->lstick_x <= jc_drv_ctx.cx_max && jc_pad->lstick_x >= jc_drv_ctx.cx_min)
			jc_drv_ctx.pos_x += 0;
		else if (jc_pad->lstick_x > jc_drv_ctx.cx_max)
			jc_drv_ctx.pos_x += ((jc_pad->lstick_x - jc_drv_ctx.cx_max) / JC_CURSOR_DIV);
		else
			jc_drv_ctx.pos_x -= ((jc_drv_ctx.cx_min - jc_pad->lstick_x) / JC_CURSOR_DIV);

		// Left stick Y.
		if (jc_pad->lstick_y <= jc_drv_ctx.cy_max && jc_pad->lstick_y >= jc_drv_ctx.cy_min)
			jc_drv_ctx.pos_y += 0;
		else if (jc_pad->lstick_y > jc_drv_ctx.cy_max)
		{
			s16 val = (jc_pad->lstick_y - jc_drv_ctx.cy_max) / JC_CURSOR_DIV;
			// Hoag has inverted Y axis.
			if (jc_pad->sio_mode)
				val *= -1;
			jc_drv_ctx.pos_y -= val;
		}
		else
		{
			s16 val = (jc_drv_ctx.cy_min - jc_pad->lstick_y) / JC_CURSOR_DIV;
			// Hoag has inverted Y axis.
			if (jc_pad->sio_mode)
				val *= -1;
			jc_drv_ctx.pos_y += val;
		}
	}
	else
	{
		// Right stick X.
		if (jc_pad->rstick_x <= jc_drv_ctx.cx_max && jc_pad->rstick_x >= jc_drv_ctx.cx_min)
			jc_drv_ctx.pos_x += 0;
		else if (jc_pad->rstick_x > jc_drv_ctx.cx_max)
			jc_drv_ctx.pos_x += ((jc_pad->rstick_x - jc_drv_ctx.cx_max) / JC_CURSOR_DIV);
		else
			jc_drv_ctx.pos_x -= ((jc_drv_ctx.cx_min - jc_pad->rstick_x) / JC_CURSOR_DIV);

		// Right stick Y.
		if (jc_pad->rstick_y <= jc_drv_ctx.cy_max && jc_pad->rstick_y >= jc_drv_ctx.cy_min)
			jc_drv_ctx.pos_y += 0;
		else if (jc_pad->rstick_y > jc_drv_ctx.cy_max)
		{
			s16 val = (jc_pad->rstick_y - jc_drv_ctx.cy_max) / JC_CURSOR_DIV;
			// Hoag has inverted Y axis.
			if (jc_pad->sio_mode)
				val *= -1;
			jc_drv_ctx.pos_y -= val;
		}
		else
		{
			s16 val = (jc_drv_ctx.cy_min - jc_pad->rstick_y) / JC_CURSOR_DIV;
			// Hoag has inverted Y axis.
			if (jc_pad->sio_mode)
				val *= -1;
			jc_drv_ctx.pos_y += val;
		}
	}

	// Ensure value inside screen limits.
	if (jc_drv_ctx.pos_x < 0)
		jc_drv_ctx.pos_x = 0;
	else if (jc_drv_ctx.pos_x > 1279)
		jc_drv_ctx.pos_x = 1279;

	if (jc_drv_ctx.pos_y < 0)
		jc_drv_ctx.pos_y = 0;
	else if (jc_drv_ctx.pos_y > 719)
		jc_drv_ctx.pos_y = 719;

	// Set cursor position.
	data->point.x = jc_drv_ctx.pos_x;
	data->point.y = jc_drv_ctx.pos_y;

	// Auto hide cursor.
	if (jc_drv_ctx.pos_x != jc_drv_ctx.pos_last_x || jc_drv_ctx.pos_y != jc_drv_ctx.pos_last_y)
	{
		jc_drv_ctx.pos_last_x = jc_drv_ctx.pos_x;
		jc_drv_ctx.pos_last_y = jc_drv_ctx.pos_y;

		jc_drv_ctx.cursor_timeout = get_tmr_ms();

		// Un hide cursor.
		if (jc_drv_ctx.cursor_hidden)
		{
			jc_drv_ctx.cursor_hidden = false;
			_nav_stop();
			lv_obj_set_hidden(jc_drv_ctx.cursor, false);
		}
	}
	else
	{
		if (!jc_drv_ctx.cursor_hidden)
		{
			if ((get_tmr_ms() - jc_drv_ctx.cursor_timeout) > 3000)
			{
				lv_obj_set_hidden(jc_drv_ctx.cursor, true);
				jc_drv_ctx.cursor_hidden = true;
			}
		}
		else
			data->state = LV_INDEV_STATE_RELEASED; // Ensure that no clicks are allowed.
	}

	static bool b_held;
	bool b = jc_pad->b || (usb_hekate_get_pad() & BIT(2));
	if (b && !b_held)
	{
		lv_obj_t *btn = _win_top_close_btn();
		nyx_action_t close_btn_action = btn ? nyx_obj_get_action(btn) : NULL;
		if (close_btn_action)
			close_btn_action(btn);
	}
	b_held = b;
}

typedef struct _system_maintenance_tasks_t
{
	union
	{
		lv_timer_t *tasks[2];
		struct
		{
			lv_timer_t *status_bar;
			lv_timer_t *dram_periodic_comp;
		} task;
	};
} system_maintenance_tasks_t;

static system_maintenance_tasks_t system_tasks;

void manual_system_maintenance(bool refresh)
{
	for (u32 task_idx = 0; task_idx < ARRAY_SIZE(system_tasks.tasks); task_idx++)
	{
		lv_timer_t *timer = system_tasks.tasks[task_idx];
		if (!timer)
			continue;

		nyx_task_t *task = lv_timer_get_user_data(timer);
		if (lv_tick_elaps(task->last_run) >= task->period)
		{
			task->last_run = lv_tick_get();
			task->cb(task->param);
			lv_timer_reset(timer);
		}
	}

	if (refresh)
	{
		_fade_finish();
		lv_refr_now(nyx_disp);
	}
}

lv_image_dsc_t *bmp_to_lvimg_obj(const char *path)
{
	u32 fsize;
	u8 *bitmap = sd_file_read(path, &fsize);
	if (!bitmap)
		return NULL;

	struct _bmp_data
	{
		u32 size;
		u32 size_x;
		u32 size_y;
		u32 offset;
	};

	struct _bmp_data bmpData;

	// Get values manually to avoid unaligned access.
	bmpData.size = bitmap[2] | bitmap[3] << 8 |
		bitmap[4] << 16 | bitmap[5] << 24;
	bmpData.offset = bitmap[10] | bitmap[11] << 8 |
		bitmap[12] << 16 | bitmap[13] << 24;
	bmpData.size_x = bitmap[18] | bitmap[19] << 8 |
		bitmap[20] << 16 | bitmap[21] << 24;
	bmpData.size_y = bitmap[22] | bitmap[23] << 8 |
		bitmap[24] << 16 | bitmap[25] << 24;
	// Sanity check.
	if (bitmap[0] == 'B' &&
		bitmap[1] == 'M' &&
		bitmap[28] == 32 && // Only 32 bit BMPs allowed.
		bmpData.size <= fsize &&
		bmpData.offset >= ALIGN(sizeof(lv_image_dsc_t), 0x10))
	{
		// Check if non-default Bottom-Top.
		bool flipped = false;
		if (bmpData.size_y & 0x80000000)
		{
			bmpData.size_y = ~(bmpData.size_y) + 1;
			flipped = true;
		}

		lv_image_dsc_t *img_desc = (lv_image_dsc_t *)bitmap;
		uptr offset_copy = ALIGN((uptr)bitmap + sizeof(lv_image_dsc_t), 0x10);
		u32 data_size = bmpData.size - bmpData.offset;

		u32 *tmp = malloc(bmpData.size);
		u32 *tmp2 = (u32 *)offset_copy;

		// Copy the unaligned data to an aligned buffer.
		memcpy((u8 *)tmp, bitmap + bmpData.offset, data_size);

		memset(img_desc, 0, sizeof(lv_image_dsc_t));
		img_desc->header.magic = LV_IMAGE_HEADER_MAGIC;
		img_desc->header.cf = LV_COLOR_FORMAT_ARGB8888;
		img_desc->header.w = bmpData.size_x;
		img_desc->header.h = bmpData.size_y;
		img_desc->header.stride = bmpData.size_x * 4;
		img_desc->data_size = data_size;
		img_desc->data = (u8 *)offset_copy;

		u32 j = 0;

		if (!flipped)
		{
			for (u32 y = 0; y < bmpData.size_y; y++)
			{
				for (u32 x = 0; x < bmpData.size_x; x++)
					tmp2[j++] = tmp[(bmpData.size_y - 1 - y ) * bmpData.size_x + x];
			}
		}
		else
		{
			for (u32 y = 0; y < bmpData.size_y; y++)
			{
				for (u32 x = 0; x < bmpData.size_x; x++)
					tmp2[j++] = tmp[y * bmpData.size_x + x];
			}
		}

		free(tmp);
	}
	else
	{
		free(bitmap);
		return NULL;
	}

	return (lv_image_dsc_t *)bitmap;
}

lv_result_t nyx_generic_onoff_toggle(lv_obj_t *btn)
{
	for (u32 i = 0; i < lv_obj_get_child_count(btn); i++)
	{
		lv_obj_t *child = lv_obj_get_child(btn, i);
		if (lv_obj_check_type(child, &lv_switch_class))
			lv_obj_set_checked(child, lv_obj_is_checked(btn));
	}

	return LV_RESULT_OK;
}

bool nyx_emmc_check_battery_enough()
{
	if (h_cfg.devmode)
		return true;

	int batt_volt = 0;

	max17050_get_property(MAX17050_VCELL, &batt_volt);

	if (batt_volt && batt_volt < 3650)
	{
		static const char * mbox_btn_map[] = { "\251", "\222OK", "\251", "" };
		nyx_mbox_create(
			"#FF8000 Battery Check#\n\n"
			"#FFDD00 Battery is not enough to carry on#\n"
			"#FFDD00 with selected operation!#\n\n"
			"Charge to at least #C7EA46 3650 mV#, and try again!",
			mbox_btn_map, NULL, LV_HOR_RES / 9 * 5);

		return false;
	}

	return true;
}

static void _nyx_sd_card_issues_warning(void *param)
{
	static const char * mbox_btn_map[] = { "\251", "\222OK", "\251", "" };
	nyx_mbox_create(
		"#FF8000 SD Card Issues Warning#\n\n"
		"#FFDD00 The SD Card is initialized in 1-bit mode!#\n"
		"#FFDD00 This might mean detached or broken connector!#\n\n"
		"You might want to check\n#C7EA46 Console Info# -> #C7EA46 microSD#",
		mbox_btn_map, NULL, LV_HOR_RES / 9 * 5);
}

static bool _obj_is_win(lv_obj_t *obj)
{
	return lv_obj_check_type(obj, &lv_obj_class) && lv_obj_get_user_flag(obj, NYX_UFLAG_WIN);
}

lv_obj_t *nyx_win_from_obj(lv_obj_t *obj)
{
	while (obj && !_obj_is_win(obj))
		obj = lv_obj_get_parent(obj);

	return obj;
}

lv_obj_t *nyx_win_get_header(lv_obj_t *win)
{
	return lv_obj_get_child(nyx_win_from_obj(win), 0);
}

lv_obj_t *nyx_win_get_content(lv_obj_t *win)
{
	return lv_obj_get_child(nyx_win_from_obj(win), 1);
}

void nyx_win_close(lv_obj_t *obj)
{
	lv_obj_t *win = nyx_win_from_obj(obj);
	if (win)
		lv_obj_delete(win);
}

lv_result_t nyx_win_close_action(lv_obj_t *btn)
{
	close_btn = NULL;

	nyx_win_close(btn);

	return LV_RESULT_INVALID;
}

lv_obj_t *nyx_win_get_footer(lv_obj_t *win)
{
	return lv_obj_get_child(nyx_win_from_obj(win), 2);
}

static lv_obj_t *_win_footer_btn(lv_obj_t *win, const char *text, nyx_action_t action, s32 index)
{
	lv_obj_t *btn = lv_button_create(nyx_win_get_footer(win));
	lv_obj_set_height(btn, NYX_FOOTER_HEIGHT - LV_DPI / 6);
	lv_obj_set_style_min_width(btn, LV_DPI * 3 / 2, 0);

	lv_obj_t *label = nyx_label_create(btn, text);
	lv_obj_center(label);

	lv_obj_move_to_index(btn, index);

	nyx_obj_set_action(btn, action);

	return btn;
}

lv_obj_t *nyx_win_add_btn(lv_obj_t *win, const char *text, nyx_action_t action)
{
	lv_obj_t *footer = nyx_win_get_footer(win);
	lv_obj_t *close = lv_obj_get_user_data(nyx_win_from_obj(win));

	return _win_footer_btn(win, text, action, close ? (s32)lv_obj_get_child_count(footer) - 1 : -1);
}

lv_obj_t *nyx_win_add_btn_left(lv_obj_t *win, const char *text, nyx_action_t action)
{
	lv_obj_t *footer = nyx_win_get_footer(win);
	lv_obj_t *spacer = NULL;

	for (u32 i = 0; !spacer && i < lv_obj_get_child_count(footer); i++)
		if (!lv_obj_check_type(lv_obj_get_child(footer, i), &lv_button_class))
			spacer = lv_obj_get_child(footer, i);

	return _win_footer_btn(win, text, action, lv_obj_get_index(spacer));
}

lv_obj_t *nyx_win_add_toggle_left(lv_obj_t *win, const char *text, nyx_action_t action)
{
	lv_obj_t *btn = nyx_win_add_btn_left(win, text, action);
	lv_obj_set_checkable(btn, true);
	lv_obj_set_style_bg_color(btn, nyx_pal.bg_light, LV_STATE_CHECKED);
	lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_style_pad_column(btn, LV_DPI / 6, 0);

	lv_obj_t *sw = lv_switch_create(btn);
	lv_obj_set_clickable(sw, false);
	lv_obj_set_size(sw, 56, 30);

	return btn;
}

static lv_obj_t *_win_add_close(lv_obj_t *win, nyx_action_t action)
{
	lv_obj_t *btn = _win_footer_btn(win, SYMBOL_CLOSE" Close", action, -1);
	lv_obj_set_user_data(win, btn);

	return btn;
}

void nyx_window_toggle_buttons(lv_obj_t *win, bool disable)
{
	lv_obj_t *footer = nyx_win_get_footer(win);

	for (u32 i = 0; i < lv_obj_get_child_count(footer); i++)
	{
		lv_obj_t *btn = lv_obj_get_child(footer, i);
		if (lv_obj_check_type(btn, &lv_button_class))
			lv_obj_set_disabled(btn, disable);
	}
}

/// Adds the content and footer of a window after its header
static void _win_create_body(lv_obj_t *win)
{
	lv_obj_t *content = lv_obj_create(win);
	lv_obj_add_style(content, &nyx_st.win_content, 0);
	lv_obj_set_width(content, LV_PCT(100));
	lv_obj_set_flex_grow(content, 1);

	lv_obj_t *footer = lv_obj_create(win);
	lv_obj_add_style(footer, &nyx_st.win_footer, 0);
	lv_obj_set_user_flag(footer, NYX_UFLAG_FOOTER, true);
	lv_obj_set_scrollable(footer, false);
	lv_obj_set_size(footer, LV_PCT(100), NYX_FOOTER_HEIGHT);
	lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

	lv_obj_t *spacer = lv_obj_create(footer);
	lv_obj_set_size(spacer, 0, 1);
	lv_obj_set_flex_grow(spacer, 1);
}

lv_obj_t *nyx_create_panel(lv_obj_t *parent)
{
	lv_obj_t *panel = nyx_cont_create(parent);
	lv_obj_set_user_flag(panel, NYX_UFLAG_WIN, true);
	lv_obj_set_size(panel, LV_PCT(100), LV_PCT(100));
	lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);

	lv_obj_t *header = nyx_cont_create(panel);
	lv_obj_set_hidden(header, true);

	_win_create_body(panel);
	lv_obj_set_style_pad_top(nyx_win_get_content(panel), 0, 0);

	return nyx_win_get_content(panel);
}

lv_obj_t *nyx_sidebar_create(lv_obj_t *parent, int32_t width)
{
	lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_ROW);
	lv_obj_set_style_pad_top(parent, LV_DPI / 6, 0);
	lv_obj_set_style_pad_bottom(parent, LV_DPI / 6, 0);
	lv_obj_set_style_pad_column(parent, LV_DPI / 4, 0);
	lv_obj_set_scrollable(parent, false);

	lv_obj_t *sidebar = nyx_cont_create(parent);
	lv_obj_set_size(sidebar, width, LV_PCT(100));
	lv_obj_set_flex_flow(sidebar, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_style_pad_row(sidebar, LV_DPI / 20, 0);
	lv_obj_set_style_pad_left(sidebar, LV_DPI / 4, 0);
	lv_obj_set_style_pad_right(sidebar, LV_DPI / 5, 0);
	lv_obj_set_style_border_side(sidebar, LV_BORDER_SIDE_RIGHT, 0);
	lv_obj_set_style_border_width(sidebar, 1, 0);
	lv_obj_set_style_border_color(sidebar, nyx_pal.line, 0);
	nyx_nav_list_set(sidebar);

	return sidebar;
}

/// Icon in a fixed width slot
static lv_obj_t *_icon_create(lv_obj_t *parent, const char *symbol)
{
	lv_obj_t *icon = nyx_label_create(parent, symbol);
	lv_obj_set_width(icon, lv_font_get_line_height(nyx_font_text) * 5 / 4);
	lv_obj_set_style_text_align(icon, LV_TEXT_ALIGN_CENTER, 0);

	return icon;
}

lv_obj_t *nyx_link_row_create(lv_obj_t *parent, const char *symbol, const char *name, const char *hint, nyx_action_t action)
{
	lv_obj_t *btn = lv_button_create(parent);
	lv_obj_add_style(btn, &nyx_st.flat_btn, 0);
	lv_obj_add_style(btn, &nyx_st.flat_btn_pr, LV_STATE_PRESSED);
	lv_obj_set_style_bg_color(btn, lv_color_white(), LV_STATE_PRESSED);
	lv_obj_set_style_bg_opa(btn, 35, LV_STATE_PRESSED);
	lv_obj_set_style_pad_hor(btn, LV_DPI / 4, 0);
	lv_obj_set_style_pad_ver(btn, hint ? LV_DPI / 25 : 0, 0);
	lv_obj_set_style_pad_column(btn, LV_DPI / 8, 0);
	lv_obj_set_width(btn, LV_PCT(100));
	lv_obj_set_height(btn, hint ? LV_SIZE_CONTENT : LV_DPI / 2);
	lv_obj_set_style_min_height(btn, LV_DPI / 2, 0);
	lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

	if (symbol)
		_icon_create(btn, symbol);

	lv_obj_t *text = nyx_cont_create(btn);
	lv_obj_set_clickable(text, false);
	lv_obj_set_flex_grow(text, 1);
	lv_obj_set_flex_flow(text, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_style_pad_row(text, 0, 0);

	lv_obj_t *label = nyx_label_create(text, name);
	lv_obj_set_width(label, LV_PCT(100));
	if (hint)
	{
		lv_obj_t *sub = nyx_hint_create(text, hint);
		lv_obj_set_width(sub, LV_PCT(100));
	}

	nyx_label_create(btn, SYMBOL_RIGHT);

	nyx_obj_set_action(btn, action);

	return btn;
}

lv_obj_t *nyx_sidebar_add(lv_obj_t *sidebar, const char *symbol, const char *name, nyx_action_t action)
{
	lv_obj_t *btn = lv_button_create(sidebar);
	lv_obj_add_style(btn, &nyx_st.flat_btn, 0);
	lv_obj_add_style(btn, &nyx_st.flat_btn_pr, LV_STATE_PRESSED);
	lv_obj_set_style_bg_color(btn, nyx_pal.bg_lighter, LV_STATE_CHECKED);
	lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_STATE_CHECKED);
	lv_obj_set_style_text_color(btn, nyx_pal.accent, LV_STATE_CHECKED);
	lv_obj_set_style_pad_hor(btn, LV_DPI / 5, 0);
	lv_obj_set_size(btn, LV_PCT(100), LV_DPI / 2);
	lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_style_pad_column(btn, LV_DPI / 10, 0);

	_icon_create(btn, symbol);

	lv_obj_t *label = nyx_label_create(btn, name);
	lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
	lv_obj_set_flex_grow(label, 1);
	lv_obj_set_height(label, lv_font_get_line_height(nyx_font_text));

	nyx_obj_set_action(btn, action);

	return btn;
}

void nyx_sidebar_select(lv_obj_t *btn)
{
	lv_obj_t *sidebar = lv_obj_get_parent(btn);
	for (u32 i = 0; i < lv_obj_get_child_count(sidebar); i++)
	{
		lv_obj_t *item = lv_obj_get_child(sidebar, i);
		lv_obj_set_checked(item, item == btn);
	}
}

static lv_obj_t *_create_window(const char *win_title, int32_t height)
{
	lv_obj_t *win = lv_obj_create(lv_screen_active());
	lv_obj_add_style(win, &nyx_st.win, 0);
	lv_obj_set_user_flag(win, NYX_UFLAG_WIN, true);
	if (lv_indev_active())
		lv_indev_wait_release(lv_indev_active());
	lv_obj_set_scrollable(win, false);
	lv_obj_set_size(win, LV_HOR_RES, height);
	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_COLUMN);

	lv_obj_t *header = lv_obj_create(win);
	lv_obj_add_style(header, &nyx_st.win_header, 0);
	lv_obj_set_scrollable(header, false);
	lv_obj_set_size(header, LV_PCT(100), NYX_HEADER_HEIGHT);
	lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

	lv_obj_t *title = nyx_label_create(header, win_title);
	lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
	lv_obj_set_flex_grow(title, 1);

	_win_create_body(win);

	return win;
}

lv_obj_t *nyx_create_standard_window(const char *win_title, nyx_action_t close_action)
{
	lv_obj_t *win = _create_window(win_title, NYX_WIN_HEIGHT);

	close_btn = _win_add_close(win, close_action ? close_action : nyx_win_close_action);

	_fade_in(win);

	return nyx_win_get_content(win);
}

static bool launch_logs_enable = false;

// True when a boot entry launches a payload
static bool _entry_is_payload(u32 idx, bool more_cfg)
{
	bool payload = false;
	u32 entry_idx = 1;

	LIST_INIT(ini_sections);
	if (ini_parse(&ini_sections, more_cfg ? "bootloader/ini" : "bootloader/hekate_ipl.ini", more_cfg))
		return true;

	LIST_FOREACH_ENTRY(ini_sec_t, ini_sec, &ini_sections, link)
	{
		if (!strcmp(ini_sec->name, "config") || ini_sec->type != INI_CHOICE)
			continue;

		if (entry_idx++ != idx)
			continue;

		LIST_FOREACH_ENTRY(ini_kv_t, kv, &ini_sec->kvs, link)
			if (!strcmp("payload", kv->key))
				payload = true;
		break;
	}

	ini_free(&ini_sections);

	return payload;
}

static void _launch_hos(u8 autoboot, u8 autoboot_list)
{
	b_cfg->boot_cfg = BOOT_CFG_AUTOBOOT_EN;
	if (launch_logs_enable)
		b_cfg->boot_cfg |= BOOT_CFG_FROM_LAUNCH;
	b_cfg->autoboot = autoboot;
	b_cfg->autoboot_list = autoboot_list;

	if (n_cfg.boot_last && autoboot && (h_cfg.autoboot != autoboot || h_cfg.autoboot_list != autoboot_list) &&
		!sd_mount() && !_entry_is_payload(autoboot, autoboot_list))
	{
		h_cfg.autoboot = autoboot;
		h_cfg.autoboot_list = autoboot_list;
		create_config_entry();
	}

	sd_end();

	nyx_usb_ctrl_stop();
	hw_deinit(false);

	nyx_chainload((void *)nyx_str->hekate);
}


void reload_nyx(lv_obj_t *obj, bool force)
{
	if (!force)
	{
		sd_mount();

		// Check that Nyx still exists.
		if (f_stat("bootloader/enodia/nyx.bin", NULL))
		{
			sd_unmount();

			if (obj)
				nyx_mbox_close(obj);

			do_auto_reload = false;

			return;
		}
	}

	b_cfg->boot_cfg = BOOT_CFG_AUTOBOOT_EN;
	b_cfg->autoboot = 0;
	b_cfg->autoboot_list = 0;
	b_cfg->extra_cfg = 0;

	sd_end();

	nyx_usb_ctrl_stop();
	hw_deinit(false);

	nyx_chainload((void *)nyx_str->hekate);
}

static lv_result_t reload_action(lv_obj_t *mbox, u32 btn_idx)
{
	if (!btn_idx)
		reload_nyx(NULL, false);

	return nyx_mbox_close_action(mbox, btn_idx);
}

static lv_result_t _removed_sd_action(lv_obj_t *mbox, u32 btn_idx)
{
	switch (btn_idx)
	{
	case 0:
		if (h_cfg.rcm_patched)
			power_set_state(POWER_OFF_REBOOT);
		else
			power_set_state(REBOOT_RCM);
		break;
	case 1:
		power_set_state(POWER_OFF_RESET);
		break;
	case 2:
		sd_end();
		do_auto_reload = false;
		break;
	}

	return nyx_mbox_close_action(mbox, btn_idx);
}

static void _check_sd_card_removed(void *params)
{
	static lv_obj_t *mbox = NULL;

	// The following checks if SDMMC_1 is initialized.
	// If yes and card was removed, shows a message box,
	// that will reload Nyx, when the card is inserted again.
	if (!do_auto_reload && sd_get_card_removed())
	{
		static const char * mbox_btn_map[] = { "\221Reboot (RCM)", "\221Power Off", "\221Do not reload", "" };
		static const char * mbox_btn_map_rcm_patched[] = { "\221Reboot", "\221Power Off", "\221Do not reload", "" };
		mbox = nyx_mbox_create("\n#FF8000 SD card was removed!#\n\n#96FF00 Nyx will reload after inserting it.#\n\n"
			"Reminder that you can use UMS instead of removing it.\n",
			h_cfg.rcm_patched ? mbox_btn_map_rcm_patched : mbox_btn_map, _removed_sd_action, LV_HOR_RES * 6 / 9);

		do_auto_reload = true;
	}

	// If in reload state and card was inserted, reload nyx.
	if (do_auto_reload && !sd_get_card_removed())
		reload_nyx(mbox, false);
}

lv_timer_t *task_emmc_errors;
static void _nyx_emmc_issues_warning(void *params)
{
	if (emmc_get_mode() < EMMC_MMC_HS400)
	{
		// Remove task.
		nyx_task_del(task_emmc_errors);
		task_emmc_errors = NULL;

		static const char * mbox_btn_map[] = { "\251", "\222OK", "\251", "" };
		nyx_mbox_create(
			"#FF8000 eMMC Issues Warning#\n\n"
			"#FFDD00 Your eMMC is initialized in a slower mode!#\n"
			"#FFDD00 This might mean hardware issues!#\n\n"
			"You might want to check\n#C7EA46 Console Info# -> #C7EA46 eMMC#",
			mbox_btn_map, NULL, LV_HOR_RES / 9 * 5);
	}
}

static lv_result_t _reboot_ofw_action(lv_obj_t *mbox, u32 btn_idx)
{
	if (!btn_idx)
		power_set_state(REBOOT_BYPASS_FUSES);

	return nyx_mbox_close_action(mbox, btn_idx);
}

static void _create_mbox_reboot_ofw()
{
	static const char * mbox_btn_map[] = { "\221OK", "\221Cancel", "" };
	nyx_mbox_create(
		"#FF8000 Warning#\n\n"
		"#FFDD00 Your real DRAM ID does not match your RAM!#\n"
		"#FFDD00 Density and rank differ!#\n\n"
		"#FFDD00 Choosing to boot that way will cause #\n"
		"#FFDD00 performance degradation or even crashes.#\n\n"
		"Do you really want to boot via OFW method?",
		mbox_btn_map, _reboot_ofw_action, LV_HOR_RES * 2 / 3);
}

static lv_result_t _reboot_action(lv_obj_t *mbox, u32 btn_idx)
{
	u8 dram_id     = fuse_read_dramid(true);
	u8 dram_id_adj = fuse_read_dramid(false);

	// No OFW support if fuses burnt to 7. Custom secmon is mandatory.
	bool t210_8gb_dramid = !h_cfg.t210b01 && dram_id     == LPDDR4_ICOSA_8GB_SAMSUNG_K4FBE3D4HM_MGXX;
	// Warn against OFW if T210B01 and dram id has the wrong density and ranks with actual ram.
	bool unmatched_fuses =  h_cfg.t210b01 && dram_id_adj == LPDDR4X_AULA_8GB_SAMSUNG_K4UBE3D4AA_MGCL && dram_id != dram_id_adj;

	nyx_mbox_close(mbox);

	switch (btn_idx)
	{
	case 0:
		if (unmatched_fuses)
			_create_mbox_reboot_ofw();
		else
			power_set_state(REBOOT_BYPASS_FUSES);
		break;
	case 1:
		if (h_cfg.rcm_patched && !t210_8gb_dramid)
			power_set_state(POWER_OFF_REBOOT);
		else
			power_set_state(REBOOT_RCM);
		break;
	}

	return LV_RESULT_INVALID;
}

static lv_result_t _poweroff_action(lv_obj_t *mbox, u32 btn_idx)
{
	if (!btn_idx)
		power_set_state(POWER_OFF_RESET);

	return nyx_mbox_close_action(mbox, btn_idx);
}

static lv_result_t _create_mbox_reload(lv_obj_t *btn)
{
	static const char * mbox_btn_map[] = { "\221Reload", "\221Cancel", "" };
	nyx_mbox_create("#FF8000 Do you really want#\n#FF8000 to reload Enodia & Nyx?#\n\n"
		"This also checks\n#96FF00 bootloader/enodia/update.bin#\nfor Enodia updates",
		mbox_btn_map, reload_action, LV_HOR_RES * 4 / 10);

	return LV_RESULT_OK;
}

static lv_result_t _create_mbox_reboot(lv_obj_t *btn)
{
	static const char * mbox_btn_map[] = { "\221OFW", "\221RCM", "\221Cancel", "" };
	static const char * mbox_btn_map_autorcm[] = { "\261OFW", "\221RCM", "\221Cancel", "" };
	static const char * mbox_btn_map_patched[] = { "\221OFW", "\221Normal", "\221Cancel", "" };

	// No OFW support if fuses burnt to 7. Custom secmon is mandatory.
	bool t210_8gb_dramid = !h_cfg.t210b01 && fuse_read_dramid(true) == LPDDR4_ICOSA_8GB_SAMSUNG_K4FBE3D4HM_MGXX;

	const char * const *map;
	if (h_cfg.rcm_patched && !t210_8gb_dramid)
		map = mbox_btn_map_patched;
	else if (t210_8gb_dramid)
		map = mbox_btn_map_autorcm;
	else
		map = !h_cfg.autorcm_enabled ? mbox_btn_map : mbox_btn_map_autorcm;

	nyx_mbox_create("#FF8000 Choose where to reboot:#", map, _reboot_action, LV_HOR_RES / 2);

	return LV_RESULT_OK;
}

static lv_result_t _create_mbox_poweroff(lv_obj_t *btn)
{
	static const char * mbox_btn_map[] = { "\221Power Off", "\221Cancel", "" };
	nyx_mbox_create("#FF8000 Do you really want#\n#FF8000 to power off?#", mbox_btn_map, _poweroff_action, LV_HOR_RES * 4 / 10);

	return LV_RESULT_OK;
}

void nyx_create_onoff_button(lv_obj_t *parent, lv_obj_t *btn, const char *btn_name, nyx_action_t action, bool transparent)
{
	// Create buttons that are flat and text, plus On/Off switch.
	lv_obj_add_style(btn, &nyx_st.flat_btn, 0);
	lv_obj_add_style(btn, &nyx_st.flat_btn_pr, LV_STATE_PRESSED);
	if (transparent)
	{
		lv_obj_set_style_bg_color(btn, lv_color_white(), LV_STATE_PRESSED);
		lv_obj_set_style_bg_opa(btn, 35, LV_STATE_PRESSED);
	}
	lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, LV_STATE_CHECKED);
	lv_obj_set_style_pad_hor(btn, LV_DPI / 4, 0);

	lv_obj_set_checkable(btn, true);
	lv_obj_set_size(btn, LV_PCT(100), LV_DPI / 2);

	lv_obj_t *label_btn = nyx_label_create(btn, btn_name);
	lv_obj_align(label_btn, LV_ALIGN_LEFT_MID, 0, 0);

	lv_obj_t *sw = lv_switch_create(btn);
	lv_obj_set_clickable(sw, false);
	lv_obj_set_size(sw, 56, 30);
	lv_obj_align(sw, LV_ALIGN_RIGHT_MID, 0, 0);

	if (action)
		nyx_obj_set_action(btn, action);
}

static void _create_tab_about(lv_obj_t * parent)
{
	lv_obj_t * lbl_credits = nyx_label_create(parent, NULL);

	lv_obj_align(lbl_credits, LV_ALIGN_TOP_LEFT, LV_DPI / 2, LV_DPI / 2);
	lv_obj_add_style(lbl_credits, &nyx_st.mono, 0);
	lv_obj_set_style_text_font(lbl_credits, &nyx_font_mono, 0);
	lv_label_set_text_static(lbl_credits,
		"#C7EA46 Enodia# (c) 2026,      #C7EA46 SylveonDeko#, based on hekate\n"
		"\n"
		"#C7EA46 hekate# (c) 2018,      #C7EA46 naehrwert#, #C7EA46 st4rk#\n"
		"       (c) 2018-2026, #C7EA46 CTCaer#\n"
		"\n"
		"#C7EA46 Nyx#    (c) 2019-2026, #C7EA46 CTCaer#\n"
		"\n"
		"Thanks to: #00CCFF derrek, nedwill, plutoo, #\n"
		"           #00CCFF shuffle2, smea, thexyz, yellows8 #\n"
		"\n"
		"Greetings to: fincs, hexkyz, SciresM,\n"
		"              Shiny Quagsire, WinterMute\n"
		"\n"
		"Open source and free packages used:                    \n" // Label width alignment padding.
		" - LVGL,\n"
		"   Copyright (c) 2016-2026, LVGL Kft\n\n"
		" - FatFs R0.13c,\n"
		"   Copyright (c) 2006-2018, ChaN\n"
		"   Copyright (c) 2018-2022, CTCaer\n\n"
		" - bcl-1.2.0,\n"
		"   Copyright (c) 2003-2006, Marcus Geelnard\n\n"
		" - blz,\n"
		"   Copyright (c) 2018, SciresM\n\n"
		" - elfload,\n"
		"   Copyright (c) 2014, Owen Shepherd\n"
		"   Copyright (c) 2018, M4xw"
	);

	lv_obj_t * lbl_octopus = nyx_label_create(parent, NULL);
	lv_obj_add_style(lbl_octopus, &nyx_st.mono, 0);
	lv_obj_set_style_text_font(lbl_octopus, &nyx_font_mono, 0);
	lv_label_set_text_static(lbl_octopus,
		"\n#00CCFF                          ___#\n"
		"#00CCFF                       .-'   `'.#\n"
		"#00CCFF                      /         \\#\n"
		"#00CCFF                      |         ;#\n"
		"#00CCFF                      |         |           ___.--,#\n"
		"#00CCFF             _.._     |0) = (0) |    _.---'`__.-( (_.#\n"
		"#00CCFF      __.--'`_.. '.__.\\    '--. \\_.-' ,.--'`     `\"\"`#\n"
		"#00CCFF     ( ,.--'`   ',__ /./;   ;, '.__.'`    __#\n"
		"#00CCFF     _`) )  .---.__.' / |   |\\   \\__..--\"\"  \"\"\"--.,_#\n"
		"#00CCFF    `---' .'.''-._.-'`_./  /\\ '.  \\ _.--''````'''--._`-.__.'#\n"
		"#00CCFF          | |  .' _.-' |  |  \\  \\  '.               `----`#\n"
		"#00CCFF           \\ \\/ .'     \\  \\   '. '-._)#\n"
		"#00CCFF            \\/ /        \\  \\    `=.__`'-.#\n"
		"#00CCFF            / /\\         `) )    / / `\"\".`\\#\n"
		"#00CCFF      , _.-'.'\\ \\        / /    ( (     / /#\n"
		"#00CCFF       `--'`   ) )    .-'.'      '.'.  | (#\n"
		"#00CCFF              (/`    ( (`          ) )  '-;    ##00FFCC [switchbrew]#\n"
		"#00CCFF               `      '-;         (-'#"
	);
	lv_obj_align_to(lbl_octopus, lbl_credits, LV_ALIGN_OUT_RIGHT_TOP, -LV_DPI / 10, 0);

	lv_obj_t *enodia_img = lv_image_create(parent);
	lv_image_set_src(enodia_img, &enodia_logo);
	lv_obj_align_to(enodia_img, lbl_octopus, LV_ALIGN_OUT_BOTTOM_LEFT, 0, LV_DPI * 2 / 3);

	lv_obj_t *author_img = lv_image_create(parent);
	lv_image_set_src(author_img, &sylveondeko_logo);
	lv_obj_align_to(author_img, lbl_octopus, LV_ALIGN_OUT_BOTTOM_RIGHT, 0, LV_DPI * 2 / 3);

	char version[32];
	s_printf(version, "Nyx %s%d.%d.%d%c", NYX_VER_RL ? "v" : "", NYX_VER_MJ, NYX_VER_MN, NYX_VER_HF, NYX_VER_RL > 'A' ? NYX_VER_RL : 0);
	lv_obj_t * lbl_ver = nyx_label_create(parent, version);
	lv_obj_add_style(lbl_ver, &nyx_st.mono, 0);
	lv_obj_set_style_text_font(lbl_ver, &nyx_font_mono, 0);
	lv_obj_align_to(lbl_ver, author_img, LV_ALIGN_OUT_BOTTOM_RIGHT, -LV_DPI / 20, LV_DPI / 4);
}

static void _update_status_bar(void *params)
{
	static char *label = NULL;

	u16 soc_temp = 0;
	u32 batt_percent = 0;
	int charge_status = 0;
	int batt_volt = 0;
	int batt_curr = 0;
	rtc_time_t time;

	// Get sensor data.
	max77620_rtc_get_time_adjusted(&time);
	soc_temp = tmp451_get_soc_temp(false);
	bq24193_get_property(BQ24193_ChargeStatus, &charge_status);
	max17050_get_property(MAX17050_RepSOC, (int *)&batt_percent);
	max17050_get_property(MAX17050_VCELL, &batt_volt);
	max17050_get_property(MAX17050_Current, &batt_curr);

	// Enable fan if more than 41 oC.
	u32 soc_temp_dec = soc_temp >> 8;
	fan_set_from_temp(soc_temp_dec);

	if (!label)
		label = (char *)malloc(512);

	// Set time and SoC temperature.
	s_printf(label, SYMBOL_CLOCK"  %02d:%02d   "SYMBOL_TEMPERATURE" %02d.%d \xC2\xB0""C",
		time.hour, time.min, soc_temp_dec, (soc_temp & 0xFF) / 10);

	lv_label_set_text(status_bar.time_temp, label);

	// Set battery percent and charging symbol.
	s_printf(label, "%d.%d%% ", (batt_percent >> 8) & 0xFF, (batt_percent & 0xFF) / 26);

	u8 batt_level = (batt_percent >> 8) & 0xFF;
	if (batt_level > 80)
		strcat(label, SYMBOL_BATTERY_FULL);
	else if (batt_level > 60)
		strcat(label, SYMBOL_BATTERY_3);
	else if (batt_level > 40)
		strcat(label, SYMBOL_BATTERY_2);
	else if (batt_level > 15)
		strcat(label, SYMBOL_BATTERY_1);
	else
		strcat(label, "#FF3C28 "SYMBOL_BATTERY_EMPTY"#");

	// Set charging symbol.
	if (charge_status)
		strcat(label, " #FFDD00 "SYMBOL_CHARGE"#");

	lv_label_set_text(status_bar.battery, label);

	// Set battery current draw and voltage.
	s_printf(label, "#%s%d", batt_curr >= 0 ? "96FF00 +" : "FF3C28 ", batt_curr / 1000);

	bool voltage_empty = batt_volt < 3200;
	s_printf(label + strlen(label), " mA# (%s%d mV%s)",
		voltage_empty ? "#FF8000 " : "", batt_volt,  voltage_empty ? " "SYMBOL_WARNING"#" : "");

	lv_label_set_text(status_bar.battery_more, label);
}

static lv_result_t _create_mbox_payloads(lv_obj_t *btn)
{
	static const char * mbox_btn_map[] = { "\251", "\222Cancel", "\251", "" };
	lv_obj_t *mbox = nyx_mbox_create("Select a payload to launch:", NULL, NULL, LV_HOR_RES * 5 / 9);

	// Create a list with all found payloads.
	lv_obj_t *list = nyx_list_create(nyx_mbox_get_content(mbox));
	payload_list = list;
	lv_obj_set_size(list, LV_HOR_RES * 3 / 7, LV_VER_RES * 3 / 7);

	if (sd_mount())
	{
		nyx_mbox_set_text(mbox, "#FFDD00 Failed to init SD!#");

		goto out_end;
	}

	dirlist_t *filelist = dirlist("bootloader/payloads", NULL, 0);
	sd_unmount();

	u32 i = 0;
	if (filelist)
	{
		while (true)
		{
			if (!filelist->name[i])
				break;
			nyx_list_add(list, NULL, filelist->name[i], launch_payload);
			i++;
		}
		free(filelist);
	}

out_end:
	nyx_mbox_add_btns(mbox, mbox_btn_map, NULL);

	return LV_RESULT_OK;
}

static lv_obj_t *launch_bg = NULL;
static bool launch_bg_done = false;

void nyx_launch_hos(u8 idx, u8 more_cfg)
{
	_launch_hos(idx, more_cfg);
}

static lv_result_t _launch_more_cfg_action(lv_obj_t *btn)
{
	_launch_hos(nyx_obj_get_idx(btn), 1);

	return LV_RESULT_OK;
}

static void _launch_bg_hide()
{
	if (n_cfg.home_screen && !launch_bg_done && hekate_bg)
	{
		lv_obj_set_hidden(launch_bg, true);
		launch_bg_done = true;
	}
}

static lv_result_t _win_launch_close_action(lv_obj_t * btn)
{
	lv_obj_t *win = nyx_win_from_obj(btn);
	lv_obj_t *grid = lv_obj_get_child(nyx_win_get_content(win), 0);

	// Cleanup icons.
	for (u32 i = 0; grid && i < lv_obj_get_child_count(grid); i++)
	{
		lv_obj_t *entry = lv_obj_get_child(lv_obj_get_child(grid, i), 0);
		lv_obj_t *img = entry ? lv_obj_get_child(entry, 0) : NULL;
		if (!img || !lv_obj_check_type(img, &lv_image_class))
			continue;

		lv_image_dsc_t *src = (lv_image_dsc_t *)lv_image_get_src(img);

		// Avoid freeing base icons.
		if ((src != icon_switch) && (src != icon_payload))
		{
			lv_image_set_src(img, NULL);
			free(src);
		}
	}

	lv_obj_delete(win);

	_launch_bg_hide();

	close_btn = NULL;

	return LV_RESULT_INVALID;
}

static lv_result_t _win_launch_list_close_action(lv_obj_t * btn)
{
	lv_obj_delete(nyx_win_from_obj(btn));

	_launch_bg_hide();

	close_btn = NULL;

	return LV_RESULT_INVALID;
}

static lv_obj_t *create_window_launch(const char *win_title)
{
	if (n_cfg.home_screen && !launch_bg_done && hekate_bg)
	{
		lv_obj_t *img = lv_image_create(lv_screen_active());
		lv_image_set_src(img, hekate_bg);

		launch_bg = img;
	}

	lv_obj_t *win = _create_window(win_title, NYX_WIN_HEIGHT);

	if (n_cfg.home_screen && !launch_bg_done && hekate_bg)
	{
		lv_obj_set_style_bg_opa(win, LV_OPA_TRANSP, 0);
		lv_obj_set_style_bg_opa(nyx_win_get_header(win), LV_OPA_TRANSP, 0);
		lv_obj_set_style_bg_opa(nyx_win_get_footer(win), LV_OPA_TRANSP, 0);
	}

	close_btn = _win_add_close(win, n_cfg.launch_list ? _win_launch_list_close_action : _win_launch_close_action);

	return nyx_win_get_content(win);
}

static lv_result_t _launch_action(lv_obj_t *btn);
static lv_result_t logs_onoff_toggle(lv_obj_t *btn);

static u32 _launch_list_add_entries(lv_obj_t *list, bool main_cfg, bool more_cfg)
{
	nyx_entries_t ents;
	u32 added = 0;

	nyx_entries_load(&ents, main_cfg, more_cfg);

	for (u32 i = 0; i < ents.count; i++)
	{
		nyx_entry_t *ent = &ents.ents[i];
		if (!ent->shown)
			continue;

		bool payload = false;
		LIST_FOREACH_ENTRY(ini_kv_t, kv, &ent->sec->kvs, link)
		{
			if (!strcmp("payload", kv->key))
				payload = true;
		}

		bool autoboot = h_cfg.autoboot == ent->idx && !!h_cfg.autoboot_list == ent->more;

		char *name = malloc(strlen(ent->sec->name) + 16);
		s_printf(name, "%s%s", ent->sec->name, autoboot ? "   "SYMBOL_OK : "");

		lv_obj_t *btn = nyx_list_add(list, payload ? SYMBOL_DOWNLOAD : SYMBOL_GPS, name, ent->more ? _launch_more_cfg_action : _launch_action);
		nyx_obj_set_idx(btn, ent->idx);
		free(name);

		if (autoboot)
			lv_obj_set_checked(btn, true);

		added++;
	}

	nyx_entries_free(&ents);

	return added;
}

static lv_result_t _create_window_home_launch_list(bool more_cfg, bool combined_cfg)
{
	lv_obj_t *win = create_window_launch(SYMBOL_GPS" Launch");

	nyx_win_add_toggle_left(win, SYMBOL_LIST" Logs", logs_onoff_toggle);
	launch_logs_enable = false;

	lv_obj_t *list = nyx_list_create(win);
	lv_obj_set_size(list, LV_PCT(100), LV_PCT(100));

	u32 entries = 0;

	if (sd_mount())
		goto out;

	entries = _launch_list_add_entries(list, !more_cfg, more_cfg || combined_cfg);

	sd_unmount();

out:
	if (!entries)
	{
		lv_obj_delete(list);
		lv_obj_t *label_error = nyx_label_create(win, NULL);
		lv_label_set_text_static(label_error,
			"#FFDD00 No boot entries found...#\n"
			"Check that #96FF00 bootloader/hekate_ipl.ini# or #96FF00 bootloader/ini/#\n"
			"contain at least one entry.");
	}

	return LV_RESULT_OK;
}

static lv_result_t _launch_action(lv_obj_t *btn)
{
	_launch_hos(nyx_obj_get_idx(btn), 0);

	return LV_RESULT_OK;
}

static lv_result_t logs_onoff_toggle(lv_obj_t *btn)
{
	launch_logs_enable = lv_obj_is_checked(btn);

	return nyx_generic_onoff_toggle(btn);
}

static lv_result_t _create_window_home_launch(lv_obj_t *btn)
{
	const u32 max_entries = n_cfg.entries_5_col ? 10 : 8;

	char *icon_path;

	lv_obj_t *win;

	bool more_cfg = false;
	bool combined_cfg = false;
	if (btn)
	{
		if (nyx_obj_get_idx(btn))
			more_cfg = true;
	}
	else
	{
		switch (n_cfg.home_screen)
		{
		case 1: // All configs.
			combined_cfg = true;
			break;
		case 3: // More configs
			more_cfg = true;
			break;
		}
	}

	if (n_cfg.launch_list)
		return _create_window_home_launch_list(more_cfg, combined_cfg);

	if (!btn)
		win = create_window_launch(SYMBOL_GPS" Enodia - Launch");
	else if (!more_cfg)
		win = create_window_launch(SYMBOL_GPS" Launch");
	else
		win = create_window_launch(SYMBOL_GPS" More Configurations");

	nyx_win_add_toggle_left(win, SYMBOL_LIST" Logs", logs_onoff_toggle);
	launch_logs_enable = false;

	lv_obj_set_scrollable(win, false);

	// Create Boot Entry buttons.
	// Buttons are 200 x 200 with 4 pixel borders.
	// Icons must be <= 192 x 192.
	const u32 cols   = n_cfg.entries_5_col ? 5 : 4;
	const u32 slot_w = n_cfg.entries_5_col ? 230 : 238;
	const u32 gap    = n_cfg.entries_5_col ? 16 : 24;

	lv_obj_t *grid = lv_obj_create(win);
	lv_obj_set_scrollable(grid, false);
	lv_obj_set_size(grid, cols * slot_w + (cols - 1) * gap, LV_SIZE_CONTENT);
	lv_obj_align(grid, LV_ALIGN_CENTER, 0, 0);
	lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
	lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
	lv_obj_set_style_pad_column(grid, gap, 0);
	lv_obj_set_style_pad_row(grid, 20, 0);

	// Parse ini boot entries and set buttons/icons.
	char *tmp_path = malloc(1024);
	u32 curr_btn_idx = 0; // Active buttons.
	nyx_entries_t ents = { 0 };

	if (sd_mount())
		goto failed_sd_mount;

	// Check if we use custom system icons.
	bool icon_sw_custom = !f_stat("bootloader/res/icon_switch_custom.bmp", NULL);
	bool icon_pl_custom = !f_stat("bootloader/res/icon_payload_custom.bmp", NULL);

	nyx_entries_load(&ents, !more_cfg, more_cfg || combined_cfg);

	// Iterate to all boot entries and load icons.
	for (u32 ent_i = 0; ent_i < ents.count; ent_i++)
	{
		nyx_entry_t *ent = &ents.ents[ent_i];
		if (!ent->shown)
			continue;

		ini_sec_t *ini_sec = ent->sec;
		u32 entry_idx = ent->idx;

		icon_path = NULL;
		bool payload = false;
		bool img_colorize = false;
		bool img_noborder = false;
		lv_image_dsc_t *bmp = NULL;

		// Check for icons.
		LIST_FOREACH_ENTRY(ini_kv_t, kv, &ini_sec->kvs, link)
		{
			if (!strcmp("icon", kv->key))
				icon_path = kv->val;
			else if (!strcmp("payload", kv->key))
				payload = true;
		}

		// If icon not found, check res folder for section_name.bmp.
		// If not, use defaults.
		if (!icon_path)
		{
			s_printf(tmp_path, "bootloader/res/%s.bmp", ini_sec->name);
			bmp = bmp_to_lvimg_obj(tmp_path);
			if (!bmp)
			{
				s_printf(tmp_path, "bootloader/res/%s_hue_nobox.bmp", ini_sec->name);
				bmp = bmp_to_lvimg_obj(tmp_path);
				if (bmp)
				{
					img_noborder = true;
					img_colorize = true;
				}
				if (!bmp)
				{
					s_printf(tmp_path, "bootloader/res/%s_hue.bmp", ini_sec->name);
					bmp = bmp_to_lvimg_obj(tmp_path);
					if (bmp)
						img_colorize = true;
				}
				if (!bmp)
				{
					s_printf(tmp_path, "bootloader/res/%s_nobox.bmp", ini_sec->name);
					bmp = bmp_to_lvimg_obj(tmp_path);
					if (bmp)
						img_noborder = true;
				}
			}

			if (!bmp && payload)
			{
				bmp = icon_payload;

				if (!icon_pl_custom)
					img_colorize = true;
			}
		}
		else
		{
			bmp = bmp_to_lvimg_obj(icon_path);

			// Check if both colorization and border are enabled.
			if (bmp && strlen(icon_path) > 14 && !memcmp(icon_path + strlen(icon_path) - 14, "_hue_nobox", 10))
			{
				img_colorize = true;
				img_noborder = true;
			}
			else
			{
				// Check if colorization is enabled.
				if (bmp && strlen(icon_path) > 8 && !memcmp(icon_path + strlen(icon_path) - 8, "_hue", 4))
					img_colorize = true;

				// Check if no border is enabled.
				if (bmp && strlen(icon_path) > 10 && !memcmp(icon_path + strlen(icon_path) - 10, "_nobox", 6))
					img_noborder = true;
			}
		}

		// Default to switch logo if no icon found at all.
		if (!bmp)
		{
			bmp = icon_switch;

			if (!icon_sw_custom)
				img_colorize = true;
		}

		lv_obj_t *slot = lv_obj_create(grid);
		lv_obj_set_scrollable(slot, false);
		lv_obj_set_size(slot, n_cfg.entries_5_col ? 230 : 238, LV_SIZE_CONTENT);
		lv_obj_set_flex_flow(slot, LV_FLEX_FLOW_COLUMN);
		lv_obj_set_flex_align(slot, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
		lv_obj_set_style_pad_row(slot, 12, 0);

		lv_obj_t *entry = lv_button_create(slot);
		lv_obj_set_size(entry, 200, 200);
		lv_obj_set_style_pad_all(entry, 0, 0);
		lv_obj_set_style_radius(entry, nyx_radius(16), 0);
		lv_obj_set_style_clip_corner(entry, true, 0);
		lv_obj_set_style_bg_color(entry, nyx_pal.bar, 0);
		lv_obj_set_style_bg_opa(entry, img_noborder ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
		lv_obj_set_style_border_width(entry, 4, 0);
		lv_obj_set_style_border_opa(entry, LV_OPA_TRANSP, 0);
		lv_obj_set_style_border_color(entry, nyx_pal.accent, LV_STATE_PRESSED);
		lv_obj_set_style_border_opa(entry, LV_OPA_COVER, LV_STATE_PRESSED);
		lv_obj_set_style_transform_width(entry, -6, LV_STATE_PRESSED);
		lv_obj_set_style_transform_height(entry, -6, LV_STATE_PRESSED);

		lv_obj_t *img = lv_image_create(entry);
		lv_image_set_src(img, bmp);
		lv_obj_set_style_radius(img, nyx_radius(12), 0);
		lv_obj_set_style_clip_corner(img, true, 0);
		lv_obj_center(img);
		if (img_colorize)
		{
			lv_obj_set_style_image_recolor(img, COLOR_HOS_TURQUOISE_EX(n_cfg.theme_color), 0);
			lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, 0);
		}

		bool autoboot = h_cfg.autoboot == entry_idx && !!h_cfg.autoboot_list == ent->more;
		if (autoboot)
		{
			lv_obj_t *badge = lv_obj_create(entry);
			lv_obj_set_size(badge, 36, 36);
			lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
			lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
			lv_obj_set_style_bg_color(badge, nyx_pal.accent, 0);
			lv_obj_set_clickable(badge, false);
			lv_obj_align(badge, LV_ALIGN_TOP_RIGHT, -8, 8);

			lv_obj_t *mark = lv_label_create(badge);
			lv_obj_set_style_text_color(mark, lv_color_black(), 0);
			lv_label_set_text_static(mark, SYMBOL_OK);
			lv_obj_center(mark);
		}

		nyx_obj_set_idx(entry, entry_idx);
		nyx_obj_set_action(entry, ent->more ? _launch_more_cfg_action : _launch_action);

		lv_obj_t *entry_label = lv_label_create(slot);
		lv_obj_add_style(entry_label, &nyx_st.hint_white, 0);
		lv_obj_set_style_text_align(entry_label, LV_TEXT_ALIGN_CENTER, 0);
		lv_label_set_long_mode(entry_label, LV_LABEL_LONG_MODE_DOTS);
		lv_obj_set_size(entry_label, LV_PCT(100), lv_font_get_line_height(nyx_font_text));
		lv_label_set_text(entry_label, ini_sec->name);

		curr_btn_idx++;

		// Check if we exceed max buttons.
		if (curr_btn_idx >= max_entries)
			break;
	}

	nyx_entries_free(&ents);

failed_sd_mount:
	sd_unmount();

	free(tmp_path);

	if (curr_btn_idx && curr_btn_idx < cols)
		lv_obj_set_width(grid, curr_btn_idx * slot_w + (curr_btn_idx - 1) * gap);

	// No boot entries found.
	if (curr_btn_idx < 1)
	{
		lv_obj_t *label_error = nyx_label_create(grid, NULL);
		if (!more_cfg)
		{
			lv_label_set_text_static(label_error,
				"#FFDD00 No main boot entries found...#\n"
				"Check that #96FF00 bootloader/hekate_ipl.ini# has boot entries\n"
				"or use #C7EA46 More configs# button for more boot entries.");
		}
		else
		{
			lv_label_set_text_static(label_error,
				"#FFDD00 No .ini or boot entries found...#\n"
				"Check that a .ini file exists in #96FF00 bootloader/ini/#\n"
				"and that it contains at least one entry.");
		}
	}

	return LV_RESULT_OK;
}

static lv_obj_t *_create_home_tile(lv_obj_t *parent, const char *symbol, const char *text, nyx_action_t action, u32 more_cfg)
{
	char btn_colored_text[64];

	lv_obj_t *btn = lv_button_create(parent);
	lv_obj_set_size(btn, 256, 256);
	lv_obj_set_style_radius(btn, nyx_radius(24), 0);
	if (hekate_bg)
	{
		lv_obj_add_style(btn, &nyx_st.transp_btn, 0);
		lv_obj_add_style(btn, &nyx_st.transp_btn_pr, LV_STATE_PRESSED);
	}

	lv_obj_t *label_btn = nyx_label_create(btn, NULL);
	lv_obj_set_style_text_font(label_btn, &nyx_symbol_120, 0);
	s_printf(btn_colored_text, "%s %s#", text_color, symbol);
	lv_label_set_text(label_btn, btn_colored_text);
	lv_obj_align(label_btn, LV_ALIGN_CENTER, 0, -28);

	lv_obj_t *label_btn2 = nyx_label_create(btn, NULL);
	s_printf(btn_colored_text, "%s %s#", text_color, text);
	lv_label_set_text(label_btn2, btn_colored_text);
	lv_obj_align(label_btn2, LV_ALIGN_BOTTOM_MID, 0, -20);

	nyx_obj_set_idx(btn, more_cfg);
	nyx_obj_set_action(btn, action);

	return btn;
}

static void _create_tab_home(lv_obj_t *parent)
{
	lv_obj_set_scrollable(parent, false);

	char btn_colored_text[64];

	// Set brand label.
	lv_obj_t *label_brand = nyx_label_create(parent, NULL);
	lv_obj_add_style(label_brand, &nyx_st.title, 0);
	s_printf(btn_colored_text, "%s%s", text_color, " Enodia#");
	lv_label_set_text(label_brand, btn_colored_text);
	lv_obj_set_pos(label_brand, 50, 60);

	// Set tagline label.
	lv_obj_t *label_tagline = lv_label_create(parent);
	lv_obj_add_style(label_tagline, &nyx_st.hint, 0);
	lv_label_set_text_static(label_tagline, "THE ALL IN ONE BOOTLOADER FOR ALL YOUR NEEDS");
	lv_obj_set_pos(label_tagline, 50, 102);

	// Launch button.
	lv_obj_t *btn = _create_home_tile(parent, SYMBOL_DOT, "Launch", _create_window_home_launch, 0);
	lv_obj_set_pos(btn, 50, 180);
	btn = _create_home_tile(parent, SYMBOL_CLOCK, "More Configs", _create_window_home_launch, 1);
	lv_obj_set_pos(btn, 341, 180);
	lv_obj_t *btn_payloads = _create_home_tile(parent, SYMBOL_OK, "Payloads", _create_mbox_payloads, 0);
	lv_obj_set_pos(btn_payloads, 632, 180);

	lv_obj_t *line_sep = nyx_line_create(parent, 1, LV_DPI * 3);
	lv_obj_align_to(line_sep, btn_payloads, LV_ALIGN_OUT_RIGHT_MID, 35, 0);

	// emuMMC manage button.
	btn = _create_home_tile(parent, SYMBOL_LIST, "emuMMC", create_win_emummc_tools, 0);
	lv_obj_set_pos(btn, 959, 180);

	lv_obj_t *bar = nyx_cont_create(parent);
	lv_obj_set_size(bar, LV_PCT(100), LV_SIZE_CONTENT);
	lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_style_pad_left(bar, 50, 0);
	lv_obj_set_style_pad_right(bar, 65, 0);
	lv_obj_set_style_pad_column(bar, LV_DPI / 6, 0);
	lv_obj_set_pos(bar, 0, 180 + 256 + LV_DPI / 3);

	if (n_cfg.classic)
	{
		nyx_btn_bg_transp(nyx_btn_create(bar, SYMBOL_SETTINGS"  Nyx Settings", create_win_nyx_options));
		lv_obj_set_flex_grow(nyx_cont_create(bar), 1);
	}

	lv_obj_t *btn_reload = nyx_btn_create(bar, SYMBOL_REFRESH"  Reload", _create_mbox_reload);
	nyx_btn_bg_transp(btn_reload);
	lv_obj_t *btn_reboot = nyx_btn_create(bar, SYMBOL_REBOOT"  Reboot", _create_mbox_reboot);
	nyx_btn_bg_transp(btn_reboot);

	lv_obj_t *btn_power_off = nyx_btn_create(bar, SYMBOL_POWER"  Power Off", _create_mbox_poweroff);
	lv_obj_set_style_margin_left(btn_power_off, LV_DPI / 3, 0);
	lv_obj_set_style_text_color(btn_power_off, COLOR_DANGER_TEXT, 0);
	nyx_btn_bg_transp(btn_power_off);
}

static void _create_status_bar()
{
	lv_obj_t *status_bar_bg = lv_obj_create(lv_layer_top());
	lv_obj_set_scrollable(status_bar_bg, false);
	lv_obj_set_clickable(status_bar_bg, false);
	status_bar.bar_bg = status_bar_bg;
	lv_obj_set_size(status_bar_bg, LV_HOR_RES, LV_VER_RES - NYX_WIN_HEIGHT);
	lv_obj_align(status_bar_bg, LV_ALIGN_BOTTOM_LEFT, 0, 0);
	lv_obj_set_style_pad_hor(status_bar_bg, LV_DPI * 6 / 11, 0);

	// Time, temperature.
	lv_obj_t *left = nyx_cont_create(status_bar_bg);
	lv_obj_set_clickable(left, false);
	lv_obj_set_flex_flow(left, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(left, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_style_pad_column(left, LV_DPI / 5, 0);
	lv_obj_align(left, LV_ALIGN_LEFT_MID, 0, 0);

	status_bar.time_temp = nyx_label_create(left, SYMBOL_CLOCK"  00:00   "SYMBOL_TEMPERATURE" 00.0 \xC2\xB0""C");

	lv_obj_t *lbl_usb = nyx_label_create(left, NULL);
	lv_obj_add_style(lbl_usb, &nyx_st.hint_white, 0);
	lv_label_set_text_static(lbl_usb, SYMBOL_DOT" USB: #8C8C8C waiting for PC#");
	lv_obj_set_hidden(lbl_usb, true);
	status_bar.usb = lbl_usb;

	// Battery percentages.
	lv_obj_t *right = nyx_cont_create(status_bar_bg);
	lv_obj_set_clickable(right, false);
	lv_obj_set_flex_flow(right, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(right, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_style_pad_column(right, LV_DPI / 5, 0);
	lv_obj_align(right, LV_ALIGN_RIGHT_MID, 0, 0);

	status_bar.battery_more = nyx_label_create(right, "#96FF00 +0 mA# (0 mV)");
	lv_obj_add_style(status_bar.battery_more, &nyx_st.hint_white, 0);

	status_bar.battery = nyx_label_create(right, "00.0% "SYMBOL_BATTERY_1);
}

static void _nyx_set_default_styles()
{
	lv_color_t tmp_color = COLOR_HOS_TURQUOISE_EX(n_cfg.theme_color);
	text_color = malloc(32);
	s_printf(text_color, "#%06X", lv_color_to_u32(tmp_color) & 0xFFFFFF);
}

lv_timer_t *task_bpmp_clock;
void first_time_bpmp_clock(void *param)
{
	// Remove task.
	nyx_task_del(task_bpmp_clock);
	task_bpmp_clock = NULL;

	// Max clock seems fine. Save it.
	n_cfg.bpmp_clock = 1;
	create_nyx_config_entry(false);
}

static void _minerva_periodic(void *param)
{
	minerva_periodic_training();
}

static void _jc_init_hw(void *param)
{
	jc_init_hw();
}

static void _nyx_main_menu()
{
	// Initialize global styles.
	_nyx_set_default_styles();

	lv_obj_t *scr = lv_obj_create(NULL);
	lv_obj_set_scrollable(scr, false);
	lv_screen_load(scr);

	if (hekate_bg)
	{
		lv_obj_t *img = lv_image_create(scr);
		lv_image_set_src(img, hekate_bg);
	}

	// Add tabview page to screen.
	lv_obj_t *tv = lv_tabview_create(scr);
	lv_tabview_set_tab_bar_size(tv, NYX_HEADER_HEIGHT);
	lv_obj_set_size(tv, LV_HOR_RES, NYX_WIN_HEIGHT);
	lv_obj_set_scrollable(lv_tabview_get_content(tv), false);

	// Add all tabs content.
	char version[32];
	s_printf(version, "Enodia v%s%c", EN_VER_STR,
			 (nyx_str->info_ex.rsvd_flags & RSVD_FLAG_DRAM_8GB) ? '*' : 0);
	lv_obj_t *tab_about = lv_tabview_add_tab(tv, version);

	lv_obj_t *tab_home = lv_tabview_add_tab(tv, SYMBOL_HOME"  Home");

	lv_obj_t *tab_tools = lv_tabview_add_tab(tv, SYMBOL_TOOLS"  Tools");

	lv_obj_t *tab_info = lv_tabview_add_tab(tv, SYMBOL_INFO"  Console Info");

	lv_obj_t *tab_options = lv_tabview_add_tab(tv, SYMBOL_SETTINGS"  Options");

	_create_tab_about(tab_about);
	_create_tab_home(tab_home);
	create_tab_tools(tab_tools);
	create_tab_info(tab_info);
	create_tab_options(tab_options);

	lv_tabview_set_active(tv, 1, LV_ANIM_OFF);

	// Create status bar.
	_create_status_bar();

	// Create tasks.
	system_tasks.task.dram_periodic_comp = nyx_task_create(_minerva_periodic, EMC_PERIODIC_TRAIN_MS, NULL);
	lv_timer_ready(system_tasks.task.dram_periodic_comp);

	system_tasks.task.status_bar = nyx_task_create(_update_status_bar, 5000, NULL);
	lv_timer_ready(system_tasks.task.status_bar);

	nyx_task_create(_check_sd_card_removed, 2000, NULL);

	task_emmc_errors = nyx_task_create(_nyx_emmc_issues_warning, 2000, NULL);
	lv_timer_ready(task_emmc_errors);

	// Create top level global line separators.
	lv_obj_t *line = nyx_line_create(lv_layer_top(), LV_HOR_RES - LV_DPI * 3 / 5, 1);
	lv_obj_set_style_bg_color(line, lv_color_hex(0xDDDDDD), 0);
	lv_obj_set_pos(line, LV_DPI * 3 / 10, NYX_HEADER_HEIGHT - 1);

	line = nyx_line_create(lv_layer_top(), LV_HOR_RES - LV_DPI * 3 / 5, 1);
	lv_obj_set_style_bg_color(line, lv_color_hex(0xDDDDDD), 0);
	lv_obj_set_pos(line, LV_DPI * 3 / 10, NYX_WIN_HEIGHT);


	main_tv = tv;
	scr_base_children = lv_obj_get_child_count(scr);

	arch_idle_init();
	nyx_usb_ctrl_start();

	// Check if Nyx was launched with a function set.
	if (nyx_str->cfg & NYX_CFG_UMS)
	{
		nyx_str->cfg &= ~(NYX_CFG_UMS);
		nyx_task_once(nyx_run_ums, (void *)&nyx_str->cfg);
	}
	else if (n_cfg.home_screen)
		_create_window_home_launch(NULL);

	if (!n_cfg.timeoffset)
		nyx_task_once(first_time_clock_edit, NULL);

	if (!n_cfg.bpmp_clock)
		task_bpmp_clock = nyx_task_create(first_time_bpmp_clock, 10000, NULL);
}

void nyx_load_and_run()
{
	memset(&system_tasks, 0, sizeof(system_maintenance_tasks_t));

	lv_init();
	lv_tick_set_cb(get_tmr_ms);
	gfx_con.fillbg = 1;

	nyx_disp = lv_display_create(1280, 720);
	lv_display_set_color_format(nyx_disp, LV_COLOR_FORMAT_XRGB8888);
	lv_display_set_buffers(nyx_disp, (void *)NYX_FB2_ADDRESS, (void *)NYX_LV_VDB_ADR, NYX_FB_SZ, LV_DISPLAY_RENDER_MODE_DIRECT);
	lv_display_set_flush_cb(nyx_disp, _disp_flush);
	usb_hekate_set_screen(fb_front);

	jc_reserve_right_rail(n_cfg.uart_ctrl);

	// Initialize Joy-Con.
	if (!n_cfg.jc_disable)
	{
		nyx_task_once(_jc_init_hw, NULL);

		nyx_bt_init();
	}

	nyx_dock_init();

	memset(&jc_drv_ctx, 0, sizeof(jc_lv_driver_t));
	jc_drv_ctx.indev_jc = lv_indev_create();
	lv_indev_set_type(jc_drv_ctx.indev_jc, LV_INDEV_TYPE_POINTER);
	lv_indev_set_read_cb(jc_drv_ctx.indev_jc, _jc_virt_mouse_read);
	lv_indev_set_long_press_time(jc_drv_ctx.indev_jc, 5000);

	nav_group = lv_group_create();
	lv_group_set_focus_cb(nav_group, _nav_focus_cb);
	lv_indev_t *indev_nav = lv_indev_create();
	lv_indev_set_type(indev_nav, LV_INDEV_TYPE_KEYPAD);
	lv_indev_set_read_cb(indev_nav, _jc_nav_read);
	lv_indev_set_group(indev_nav, nav_group);
	close_btn = NULL;

	// Initialize touch.
	touch_enabled = !touch_power_on();
	jc_drv_ctx.indev_touch = lv_indev_create();
	lv_indev_set_type(jc_drv_ctx.indev_touch, LV_INDEV_TYPE_POINTER);
	lv_indev_set_read_cb(jc_drv_ctx.indev_touch, _fts_touch_read);
	lv_indev_set_long_press_time(jc_drv_ctx.indev_touch, 5000);
	touchpad.touch = false;

	// Initialize temperature sensor.
	tmp451_init();

	// Set hekate theme based on chosen hue.
	lv_display_set_theme(nyx_disp, nyx_theme_init(nyx_disp, n_cfg.theme_bg, n_cfg.theme_color, &(nyx_theme_opts_t){ n_cfg.corners, n_cfg.large_text, n_cfg.high_contrast, n_cfg.reduce_motion }));

	lv_obj_t *layers[] = { lv_layer_top(), lv_layer_sys() };
	for (u32 i = 0; i < ARRAY_SIZE(layers); i++)
	{
		lv_obj_set_style_text_color(layers[i], nyx_pal.text, 0);
		lv_obj_set_style_text_font(layers[i], nyx_font_text, 0);
	}

	// Create main menu
	_nyx_main_menu();

	jc_drv_ctx.cursor = lv_image_create(lv_layer_sys());
	lv_image_set_src(jc_drv_ctx.cursor, &touch_cursor);
	lv_obj_set_hidden(jc_drv_ctx.cursor, true);
	lv_indev_set_cursor(jc_drv_ctx.indev_jc, jc_drv_ctx.cursor);
	jc_drv_ctx.cursor_hidden = true;

	// Check if sd card issues.
	if (sd_get_mode() == SD_1BIT_HS25)
		nyx_task_once(_nyx_sd_card_issues_warning, NULL);

	// Gui loop.
	if (h_cfg.t210b01)
	{
		// Minerva not supported on T210B01 yet. Slight power saving via spinlock.
		while (true)
		{
			arch_cpu_boost(true);
			lv_timer_handler();
			arch_cpu_boost(false);
			usleep(1000);
		}
	}
	else
	{
		// Alternate DRAM frequencies. Total stall < 1ms. Saves 300+ mW.
		while (true)
		{
			minerva_change_freq(FREQ_1600);  // Takes 295 us.

			arch_cpu_boost(true);
			lv_timer_handler();
			arch_cpu_boost(false);

			minerva_change_freq(FREQ_800);   // Takes 80 us.
			usleep(1000);
		}
	}
}

void nyx_chainload(void *entry)
{
	nyx64_jump((u32)(uptr)entry);
}

void nyx_reboot(bool ofw)
{
	if (ofw)
	{
		power_set_state(REBOOT_BYPASS_FUSES);
		return;
	}

	u8 dram_id = fuse_read_dramid(true);
	bool t210_8gb_dramid = !h_cfg.t210b01 && dram_id == LPDDR4_ICOSA_8GB_SAMSUNG_K4FBE3D4HM_MGXX;

	if (h_cfg.rcm_patched && !t210_8gb_dramid)
		power_set_state(POWER_OFF_REBOOT);
	else
		power_set_state(REBOOT_RCM);
}

void nyx_status_bar_usb(u32 state)
{
	if (!status_bar.usb)
		return;

	lv_label_set_text_static(status_bar.usb, state == 2 ? SYMBOL_DOT" USB: #96FF00 PC connected#" : SYMBOL_DOT" USB: #8C8C8C waiting for PC#");
	if (state)
		lv_obj_set_hidden(status_bar.usb, false);
	else
		lv_obj_set_hidden(status_bar.usb, true);
}

lv_color_t nyx_recolor_remap(lv_color_t color)
{
	if (n_cfg.theme_color && color.red == 0xC7 && color.green == 0xEA && color.blue == 0x46)
		return nyx_pal.accent;

	return color;
}

static lv_obj_t *op_cancel_btn;

static lv_result_t _op_cancel_action(lv_obj_t *btn)
{
	return LV_RESULT_OK;
}

lv_obj_t *nyx_op_cancel_create(lv_obj_t *win)
{
	op_cancel_btn = nyx_win_add_btn_left(win, SYMBOL_CLOSE" Cancel (B)", _op_cancel_action);
	lv_obj_set_style_bg_color(op_cancel_btn, COLOR_DANGER, 0);
	lv_obj_set_style_text_color(op_cancel_btn, lv_color_white(), 0);

	return op_cancel_btn;
}

void nyx_op_cancel_end()
{
	if (op_cancel_btn)
		lv_obj_delete(op_cancel_btn);
	op_cancel_btn = NULL;
}

static bool _obj_hit(lv_obj_t *obj, s32 x, s32 y)
{
	lv_area_t area;
	lv_obj_get_coords(obj, &area);

	return x >= area.x1 && x <= area.x2 && y >= area.y1 && y <= area.y2;
}

bool nyx_op_cancel_check()
{
	if (btn_read_vol() == (BTN_VOL_UP | BTN_VOL_DOWN))
		return true;

	if (!op_cancel_btn)
		return false;

	jc_gamepad_rpt_t *jc_pad = joycon_poll();
	if ((jc_pad && jc_pad->b) || (usb_hekate_get_pad() & BIT(2)))
		return true;

	touch_event_t event;
	if (touch_enabled && !touch_poll(&event) && event.touch && _obj_hit(op_cancel_btn, event.x, event.y))
		return true;

	u32 x, y;
	return usb_hekate_get_touch(&x, &y) > 0 && _obj_hit(op_cancel_btn, x, y);
}
