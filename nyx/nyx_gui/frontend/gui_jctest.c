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
#include <usb/usb_hekate.h>

#include "gui.h"
#include "gui_jctest.h"

#define JT_PAD_SIZE   200
#define JT_DOT_SIZE   18
#define JT_DEF_CENTER 0x800
#define JT_DEF_RANGE  0x580

typedef struct _jt_btn_t
{
	const char *name;
	u32 mask;
} jt_btn_t;

static const jt_btn_t jt_btns_l[] = {
	{ "ZL", BIT(23) }, { "L", BIT(22) }, { "-", BIT(8) }, { "L3", BIT(11) }, { "Cap", BIT(13) },
	{ "Up", BIT(17) }, { "Down", BIT(16) }, { "Left", BIT(19) }, { "Right", BIT(18) },
	{ "SL", BIT(21) }, { "SR", BIT(20) }
};

static const jt_btn_t jt_btns_r[] = {
	{ "ZR", BIT(7) }, { "R", BIT(6) }, { "+", BIT(9) }, { "R3", BIT(10) }, { "Home", BIT(12) },
	{ "A", BIT(3) }, { "B", BIT(2) }, { "X", BIT(1) }, { "Y", BIT(0) },
	{ "SL", BIT(5) }, { "SR", BIT(4) }
};

typedef struct _jt_side_t
{
	lv_obj_t *dot;
	lv_obj_t *values;
	lv_obj_t *btns[ARRAY_SIZE(jt_btns_l)];
	u16 cx, cy;
	u16 x_min, x_max, y_min, y_max;
} jt_side_t;

static struct
{
	jt_side_t l;
	jt_side_t r;
	lv_timer_t *task;
	lv_obj_t *win;
} jt;

bool nyx_pad_test_active;

static void _jt_cal_set(jt_side_t *side, jc_info_t *info)
{
	if (info->factory_cal || info->user_cal)
	{
		side->cx    = info->stick_cx;
		side->cy    = info->stick_cy;
		side->x_min = info->stick_x_min;
		side->x_max = info->stick_x_max;
		side->y_min = info->stick_y_min;
		side->y_max = info->stick_y_max;
	}

	if (!side->cx || !side->x_min || !side->x_max || !side->y_min || !side->y_max)
	{
		side->cx = side->cy = JT_DEF_CENTER;
		side->x_min = side->x_max = side->y_min = side->y_max = JT_DEF_RANGE;
	}
}

static s32 _jt_percent(s32 raw, s32 center, s32 below, s32 above)
{
	s32 d = raw - center;
	s32 pct = d * 100 / (d < 0 ? below : above);

	return MAX(-100, MIN(100, pct));
}

static void _jt_side_update(jt_side_t *side, bool conn, u16 raw_x, u16 raw_y, u32 buttons, const jt_btn_t *map, u32 count)
{
	char text[96];

	if (!conn)
	{
		lv_label_set_text(side->values, "#FF8000 Not connected#");
		lv_obj_set_hidden(side->dot, true);
		return;
	}

	s32 px = _jt_percent(raw_x, side->cx, side->x_min, side->x_max);
	s32 py = _jt_percent(raw_y, side->cy, side->y_min, side->y_max);

	u32 drift = 0;
	for (u32 d = 0; d * d < (u32)(px * px + py * py); d++)
		drift = d + 1;
	drift = MIN(drift, 100u);

	const char *color = drift < 10 ? "C7EA46" : (drift < 20 ? "FFDD00" : "FF6B60");
	s_printf(text, "X %d%%  Y %d%%\nRaw %d, %d\n#%s Off center %d%%#", px, py, raw_x, raw_y, color, drift);
	lv_label_set_text(side->values, text);

	s32 half = (JT_PAD_SIZE - JT_DOT_SIZE) / 2;
	lv_obj_set_hidden(side->dot, false);
	lv_obj_align(side->dot, LV_ALIGN_CENTER, px * half / 100, -py * half / 100);

	for (u32 i = 0; i < count; i++)
		lv_obj_set_checked(side->btns[i], buttons & map[i].mask);
}

static lv_result_t _jt_close_action(lv_obj_t *btn);

static void _jt_task(void *param)
{
	jc_gamepad_rpt_t *pad = joycon_poll();
	if (!pad)
		return;

	u32 buttons = pad->buttons | usb_hekate_get_pad();
	if ((buttons & (BIT(8) | BIT(9))) == (BIT(8) | BIT(9)))
	{
		_jt_close_action(jt.win);
		return;
	}

	_jt_side_update(&jt.l, pad->conn_l, pad->lstick_x, pad->lstick_y, buttons, jt_btns_l, ARRAY_SIZE(jt_btns_l));
	_jt_side_update(&jt.r, pad->conn_r, pad->rstick_x, pad->rstick_y, buttons, jt_btns_r, ARRAY_SIZE(jt_btns_r));
}

static lv_result_t _jt_close_action(lv_obj_t *btn)
{
	nyx_task_del(jt.task);
	jt.task = NULL;
	jt.win = NULL;
	nyx_pad_test_active = false;

	return nyx_win_close_action(btn);
}

static void _jt_side_create(lv_obj_t *parent, jt_side_t *side, const char *title, const jt_btn_t *map, u32 count)
{
	lv_obj_t *col = nyx_section_create(parent, title, (LV_HOR_RES / 9) * 4);
	lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_style_pad_row(col, LV_DPI / 6, 0);

	lv_obj_t *row = nyx_cont_create(col);
	lv_obj_set_width(row, LV_PCT(100));
	lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

	lv_obj_t *area = lv_obj_create(row);
	lv_obj_set_size(area, JT_PAD_SIZE, JT_PAD_SIZE);
	lv_obj_set_scrollable(area, false);
	lv_obj_set_style_radius(area, LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_bg_opa(area, LV_OPA_COVER, 0);
	lv_obj_set_style_bg_color(area, nyx_pal.bg_light, 0);
	lv_obj_set_style_border_width(area, 2, 0);
	lv_obj_set_style_border_color(area, nyx_pal.line, 0);

	lv_obj_t *hline = lv_obj_create(area);
	lv_obj_set_size(hline, JT_PAD_SIZE - 20, 1);
	lv_obj_set_style_bg_opa(hline, LV_OPA_COVER, 0);
	lv_obj_set_style_bg_color(hline, nyx_pal.line, 0);
	lv_obj_center(hline);

	lv_obj_t *vline = lv_obj_create(area);
	lv_obj_set_size(vline, 1, JT_PAD_SIZE - 20);
	lv_obj_set_style_bg_opa(vline, LV_OPA_COVER, 0);
	lv_obj_set_style_bg_color(vline, nyx_pal.line, 0);
	lv_obj_center(vline);

	side->dot = lv_obj_create(area);
	lv_obj_set_size(side->dot, JT_DOT_SIZE, JT_DOT_SIZE);
	lv_obj_set_style_radius(side->dot, LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_bg_opa(side->dot, LV_OPA_COVER, 0);
	lv_obj_set_style_bg_color(side->dot, nyx_pal.accent, 0);
	lv_obj_center(side->dot);

	side->values = nyx_label_create(row, "");
	lv_obj_set_width(side->values, LV_DPI * 2);

	lv_obj_t *grid = nyx_cont_create(col);
	lv_obj_set_width(grid, LV_PCT(100));
	lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
	lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_style_pad_gap(grid, LV_DPI / 12, 0);

	for (u32 i = 0; i < count; i++)
	{
		lv_obj_t *btn = nyx_btn_create(grid, map[i].name, NULL);
		lv_obj_set_size(btn, LV_DPI * 9 / 10, LV_DPI * 4 / 10);
		lv_obj_set_clickable(btn, false);
		lv_obj_set_style_bg_color(btn, nyx_pal.accent, LV_STATE_CHECKED);
		lv_obj_set_style_text_color(btn, nyx_pal.bg_dark, LV_STATE_CHECKED);
		side->btns[i] = btn;
	}
}

lv_result_t create_window_jc_test(lv_obj_t *btn)
{
	lv_obj_t *win = nyx_create_standard_window(SYMBOL_KEYBOARD" Controller Test", _jt_close_action);
	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(win, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
	lv_obj_set_style_pad_top(win, LV_DPI / 6, 0);
	jt.win = win;

	lv_obj_t *hint = nyx_label_create(nyx_win_get_footer(nyx_win_from_obj(win)), "Let go of the sticks to check drift. Hold + and - to close.");
	lv_obj_add_style(hint, &nyx_st.hint, 0);
	lv_obj_move_to_index(hint, 0);

	memset(&jt.l, 0, sizeof(jt.l));
	memset(&jt.r, 0, sizeof(jt.r));

	jc_info_t info_l, info_r;
	jc_get_info(&info_l, &info_r);
	_jt_cal_set(&jt.l, &info_l);
	_jt_cal_set(&jt.r, &info_r);

	_jt_side_create(win, &jt.l, "Left", jt_btns_l, ARRAY_SIZE(jt_btns_l));
	_jt_side_create(win, &jt.r, "Right", jt_btns_r, ARRAY_SIZE(jt_btns_r));

	nyx_pad_test_active = true;
	jt.task = nyx_task_create(_jt_task, 50, NULL);
	_jt_task(NULL);

	return LV_RESULT_OK;
}
