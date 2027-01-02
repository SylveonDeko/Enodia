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

#include "nyx_theme.h"
#include <libs/lvgl/src/themes/lv_theme_private.h>

#define RADIUS_SMALL  nyx_radius(6)
#define RADIUS        nyx_radius(10)
#define RADIUS_LARGE  nyx_radius(16)
#define PAD_SMALL     8
#define PAD           16
#define PAD_LARGE     24
#define TRANS_TIME    120

uint32_t theme_bg_color;
uint32_t nyx_corners;
bool nyx_reduce_motion;
const lv_font_t *nyx_font_text = &nyx_font_20;
const lv_font_t *nyx_font_code = &nyx_font_mono;
static bool high_contrast;
nyx_palette_t nyx_pal;
nyx_styles_t nyx_st;

static lv_theme_t theme;

static struct
{
	lv_style_t scr;
	lv_style_t cont;
	lv_style_t scrollbar;
	lv_style_t scrollbar_scrolled;
	lv_style_t btn;
	lv_style_t btn_pr;
	lv_style_t btn_chk;
	lv_style_t disabled;
	lv_style_t transition;
	lv_style_t accent_bg;
	lv_style_t bar_bg;
	lv_style_t circle;
	lv_style_t knob;
	lv_style_t knob_pr;
	lv_style_t sw_knob;
	lv_style_t cb_marker;
	lv_style_t cb_marker_chk;
	lv_style_t dd_list;
	lv_style_t dd_sel;
	lv_style_t roller;
	lv_style_t roller_sel;
	lv_style_t mbox;
	lv_style_t mbox_backdrop;
	lv_style_t mbox_footer;
	lv_style_t mbox_header;
	lv_style_t mbox_btn;
	lv_style_t mbox_btn_pr;
	lv_style_t mbox_content;
	lv_style_t tab_bar;
	lv_style_t tab_btn;
	lv_style_t tab_btn_chk;
	lv_style_t tab_btn_pr;
	lv_style_t ta;
	lv_style_t ta_cursor;
	lv_style_t table_cell;
	lv_style_t arc_indic;
	lv_style_t line;
	lv_style_t focus_ring;
} s;

int32_t nyx_radius(int32_t r)
{
	if (nyx_corners == NYX_CORNERS_SQUARE)
		return 0;
	if (nyx_corners == NYX_CORNERS_SUBTLE)
		return (r * 2 + 4) / 5;

	return r;
}

static lv_color_t _hex_bg(uint32_t base, uint32_t add, uint32_t def)
{
	return lv_color_hex(base ? (base + add) : def);
}

static void _palette_init(uint32_t bg, uint16_t hue)
{
	nyx_pal.accent      = hue ? lv_color_hsv_to_rgb(hue, 100, 100) : lv_color_hsv_to_rgb(53, 8, 90);
	nyx_pal.accent_dark = hue ? lv_color_hsv_to_rgb(hue, 100, 64)  : lv_color_hsv_to_rgb(53, 8, 58);
	nyx_pal.orange      = lv_color_hex(0xFF5500);
	nyx_pal.text        = lv_color_hex(0xFBFBFB);
	nyx_pal.text_dim    = lv_color_hex(0x9A9A9A);
	nyx_pal.bg_dark     = lv_color_hex(bg ? (bg - 0x0B0B0B) : 0x121212);
	nyx_pal.bg          = lv_color_hex(bg);
	nyx_pal.bg_light    = _hex_bg(bg, 0x101010, 0x2D2D2D);
	nyx_pal.bg_lighter  = _hex_bg(bg, 0x191919, 0x363636);
	nyx_pal.bar         = _hex_bg(bg, 0x202020, 0x3D3D3D);
	nyx_pal.press       = _hex_bg(bg, 0x232323, 0x404040);
	nyx_pal.line        = _hex_bg(bg, 0x383838, 0x555555);

	if (high_contrast)
	{
		nyx_pal.text     = lv_color_white();
		nyx_pal.text_dim = lv_color_hex(0xE0E0E0);
		nyx_pal.line     = lv_color_hex(0xA0A0A0);
	}
}

static void _style_reset(lv_style_t *style)
{
	if (style->prop_cnt)
		lv_style_reset(style);
	else
		lv_style_init(style);
}

static void _styles_init()
{
	static const lv_style_prop_t trans_props[] = {
		LV_STYLE_BG_COLOR, LV_STYLE_BG_OPA, LV_STYLE_TEXT_COLOR, LV_STYLE_BORDER_COLOR,
		LV_STYLE_TRANSFORM_WIDTH, LV_STYLE_TRANSFORM_HEIGHT, 0
	};
	static lv_style_transition_dsc_t trans;
	lv_style_transition_dsc_init(&trans, trans_props, lv_anim_path_ease_out, nyx_reduce_motion ? 0 : TRANS_TIME, 0, NULL);

	_style_reset(&s.transition);
	lv_style_set_transition(&s.transition, &trans);

	_style_reset(&s.scr);
	lv_style_set_bg_opa(&s.scr, LV_OPA_COVER);
	lv_style_set_bg_color(&s.scr, nyx_pal.bg);
	lv_style_set_text_color(&s.scr, nyx_pal.text);
	lv_style_set_text_font(&s.scr, nyx_font_text);
	lv_style_set_line_color(&s.scr, nyx_pal.line);

	_style_reset(&s.cont);
	lv_style_set_bg_opa(&s.cont, LV_OPA_TRANSP);
	lv_style_set_border_width(&s.cont, 0);
	lv_style_set_pad_all(&s.cont, 0);
	lv_style_set_pad_gap(&s.cont, PAD_SMALL);
	lv_style_set_radius(&s.cont, 0);

	_style_reset(&s.scrollbar);
	lv_style_set_bg_color(&s.scrollbar, nyx_pal.line);
	lv_style_set_bg_opa(&s.scrollbar, LV_OPA_60);
	lv_style_set_radius(&s.scrollbar, LV_RADIUS_CIRCLE);
	lv_style_set_width(&s.scrollbar, 5);
	lv_style_set_pad_all(&s.scrollbar, 5);

	_style_reset(&s.scrollbar_scrolled);
	lv_style_set_bg_opa(&s.scrollbar_scrolled, LV_OPA_COVER);

	_style_reset(&s.btn);
	lv_style_set_bg_opa(&s.btn, LV_OPA_COVER);
	lv_style_set_bg_color(&s.btn, nyx_pal.bg_light);
	lv_style_set_radius(&s.btn, RADIUS);
	lv_style_set_text_color(&s.btn, nyx_pal.text);
	lv_style_set_pad_hor(&s.btn, PAD);
	lv_style_set_pad_ver(&s.btn, PAD_SMALL + 2);
	lv_style_set_pad_gap(&s.btn, PAD_SMALL);
	lv_style_set_border_width(&s.btn, high_contrast ? 2 : 0);
	lv_style_set_border_color(&s.btn, nyx_pal.line);

	_style_reset(&s.btn_pr);
	lv_style_set_bg_color(&s.btn_pr, nyx_pal.press);
	lv_style_set_transform_width(&s.btn_pr, -2);
	lv_style_set_transform_height(&s.btn_pr, -2);

	_style_reset(&s.btn_chk);
	lv_style_set_bg_color(&s.btn_chk, nyx_pal.accent_dark);
	lv_style_set_text_color(&s.btn_chk, nyx_pal.text);

	_style_reset(&s.disabled);
	lv_style_set_opa(&s.disabled, LV_OPA_40);

	_style_reset(&s.accent_bg);
	lv_style_set_bg_opa(&s.accent_bg, LV_OPA_COVER);
	lv_style_set_bg_color(&s.accent_bg, nyx_pal.accent);

	_style_reset(&s.bar_bg);
	lv_style_set_bg_opa(&s.bar_bg, LV_OPA_COVER);
	lv_style_set_bg_color(&s.bar_bg, nyx_pal.bar);
	lv_style_set_radius(&s.bar_bg, LV_RADIUS_CIRCLE);

	_style_reset(&s.circle);
	lv_style_set_radius(&s.circle, LV_RADIUS_CIRCLE);

	_style_reset(&s.knob);
	lv_style_set_bg_opa(&s.knob, LV_OPA_COVER);
	lv_style_set_bg_color(&s.knob, nyx_pal.text);
	lv_style_set_radius(&s.knob, LV_RADIUS_CIRCLE);
	lv_style_set_pad_all(&s.knob, 6);
	lv_style_set_shadow_width(&s.knob, 8);
	lv_style_set_shadow_color(&s.knob, lv_color_black());
	lv_style_set_shadow_opa(&s.knob, LV_OPA_40);

	_style_reset(&s.knob_pr);
	lv_style_set_transform_width(&s.knob_pr, 3);
	lv_style_set_transform_height(&s.knob_pr, 3);

	_style_reset(&s.sw_knob);
	lv_style_set_pad_all(&s.sw_knob, -3);

	_style_reset(&s.cb_marker);
	lv_style_set_radius(&s.cb_marker, RADIUS_SMALL);
	lv_style_set_border_width(&s.cb_marker, 2);
	lv_style_set_border_color(&s.cb_marker, nyx_pal.line);
	lv_style_set_bg_opa(&s.cb_marker, LV_OPA_TRANSP);
	lv_style_set_pad_all(&s.cb_marker, 3);
	lv_style_set_text_font(&s.cb_marker, &nyx_symbol_20);

	_style_reset(&s.cb_marker_chk);
	lv_style_set_bg_opa(&s.cb_marker_chk, LV_OPA_COVER);
	lv_style_set_bg_color(&s.cb_marker_chk, nyx_pal.accent_dark);
	lv_style_set_border_color(&s.cb_marker_chk, nyx_pal.accent_dark);
	lv_style_set_bg_image_src(&s.cb_marker_chk, SYMBOL_OK);
	lv_style_set_text_color(&s.cb_marker_chk, nyx_pal.text);

	_style_reset(&s.dd_list);
	lv_style_set_bg_opa(&s.dd_list, LV_OPA_COVER);
	lv_style_set_bg_color(&s.dd_list, nyx_pal.bg_light);
	lv_style_set_radius(&s.dd_list, RADIUS);
	lv_style_set_pad_all(&s.dd_list, PAD_SMALL);
	lv_style_set_text_line_space(&s.dd_list, PAD);
	lv_style_set_shadow_width(&s.dd_list, 24);
	lv_style_set_shadow_color(&s.dd_list, lv_color_black());
	lv_style_set_shadow_opa(&s.dd_list, LV_OPA_50);
	lv_style_set_max_height(&s.dd_list, 440);

	_style_reset(&s.dd_sel);
	lv_style_set_bg_opa(&s.dd_sel, LV_OPA_COVER);
	lv_style_set_bg_color(&s.dd_sel, nyx_pal.accent_dark);
	lv_style_set_radius(&s.dd_sel, RADIUS_SMALL);

	_style_reset(&s.roller);
	lv_style_set_bg_opa(&s.roller, LV_OPA_COVER);
	lv_style_set_bg_color(&s.roller, nyx_pal.bg_dark);
	lv_style_set_radius(&s.roller, RADIUS);
	lv_style_set_text_color(&s.roller, nyx_pal.text_dim);
	lv_style_set_text_line_space(&s.roller, PAD);
	lv_style_set_text_align(&s.roller, LV_TEXT_ALIGN_CENTER);
	lv_style_set_pad_hor(&s.roller, PAD);

	_style_reset(&s.roller_sel);
	lv_style_set_bg_opa(&s.roller_sel, LV_OPA_COVER);
	lv_style_set_bg_color(&s.roller_sel, nyx_pal.bg_lighter);
	lv_style_set_text_color(&s.roller_sel, nyx_pal.accent);

	_style_reset(&nyx_st.list);
	lv_style_set_bg_opa(&nyx_st.list, LV_OPA_COVER);
	lv_style_set_bg_color(&nyx_st.list, nyx_pal.bg_dark);
	lv_style_set_radius(&nyx_st.list, RADIUS);
	lv_style_set_pad_all(&nyx_st.list, PAD_SMALL);
	lv_style_set_pad_row(&nyx_st.list, 0);
	lv_style_set_clip_corner(&nyx_st.list, true);

	_style_reset(&nyx_st.list_btn);
	lv_style_set_bg_opa(&nyx_st.list_btn, LV_OPA_TRANSP);
	lv_style_set_bg_color(&nyx_st.list_btn, nyx_pal.bg_lighter);
	lv_style_set_radius(&nyx_st.list_btn, 0);
	lv_style_set_min_height(&nyx_st.list_btn, 52);
	lv_style_set_border_side(&nyx_st.list_btn, LV_BORDER_SIDE_BOTTOM);
	lv_style_set_border_width(&nyx_st.list_btn, 1);
	lv_style_set_border_color(&nyx_st.list_btn, high_contrast ? nyx_pal.line : nyx_pal.bg_light);
	lv_style_set_pad_hor(&nyx_st.list_btn, PAD);
	lv_style_set_pad_ver(&nyx_st.list_btn, PAD_SMALL + 4);
	lv_style_set_pad_column(&nyx_st.list_btn, PAD);
	lv_style_set_text_color(&nyx_st.list_btn, nyx_pal.text);

	_style_reset(&nyx_st.list_btn_pr);
	lv_style_set_bg_opa(&nyx_st.list_btn_pr, LV_OPA_COVER);

	_style_reset(&nyx_st.list_btn_chk);
	lv_style_set_text_color(&nyx_st.list_btn_chk, nyx_pal.accent);

	_style_reset(&nyx_st.list_text);
	lv_style_set_text_color(&nyx_st.list_text, nyx_pal.text_dim);
	lv_style_set_pad_hor(&nyx_st.list_text, PAD);
	lv_style_set_pad_ver(&nyx_st.list_text, PAD_SMALL);

	_style_reset(&s.mbox);
	lv_style_set_bg_opa(&s.mbox, LV_OPA_COVER);
	lv_style_set_bg_color(&s.mbox, nyx_pal.bg_light);
	lv_style_set_radius(&s.mbox, RADIUS_LARGE);
	lv_style_set_pad_all(&s.mbox, PAD_LARGE);
	lv_style_set_pad_row(&s.mbox, PAD);
	lv_style_set_shadow_width(&s.mbox, 40);
	lv_style_set_shadow_color(&s.mbox, lv_color_black());
	lv_style_set_shadow_opa(&s.mbox, LV_OPA_60);
	lv_style_set_border_width(&s.mbox, 1);
	lv_style_set_border_color(&s.mbox, nyx_pal.bar);

	_style_reset(&s.mbox_backdrop);
	lv_style_set_bg_opa(&s.mbox_backdrop, LV_OPA_50);
	lv_style_set_bg_color(&s.mbox_backdrop, lv_color_black());

	_style_reset(&s.mbox_header);
	lv_style_set_border_side(&s.mbox_header, LV_BORDER_SIDE_BOTTOM);
	lv_style_set_border_width(&s.mbox_header, 1);
	lv_style_set_border_color(&s.mbox_header, nyx_pal.bar);
	lv_style_set_pad_bottom(&s.mbox_header, PAD_SMALL);

	_style_reset(&s.mbox_footer);
	lv_style_set_pad_column(&s.mbox_footer, PAD);
	lv_style_set_pad_top(&s.mbox_footer, PAD_SMALL);
	lv_style_set_height(&s.mbox_footer, LV_SIZE_CONTENT);

	_style_reset(&s.focus_ring);
	lv_style_set_outline_width(&s.focus_ring, 3);
	lv_style_set_outline_color(&s.focus_ring, nyx_pal.accent);
	lv_style_set_outline_pad(&s.focus_ring, -3);
	lv_style_set_outline_opa(&s.focus_ring, LV_OPA_COVER);

	_style_reset(&s.mbox_btn);
	lv_style_set_bg_color(&s.mbox_btn, nyx_pal.bar);
	lv_style_set_height(&s.mbox_btn, LV_SIZE_CONTENT);
	lv_style_set_min_width(&s.mbox_btn, 180);

	_style_reset(&s.mbox_btn_pr);
	lv_style_set_bg_color(&s.mbox_btn_pr, nyx_pal.line);

	_style_reset(&s.mbox_content);
	lv_style_set_text_align(&s.mbox_content, LV_TEXT_ALIGN_CENTER);
	lv_style_set_pad_row(&s.mbox_content, PAD);

	_style_reset(&nyx_st.win);
	lv_style_set_bg_opa(&nyx_st.win, LV_OPA_COVER);
	lv_style_set_bg_color(&nyx_st.win, nyx_pal.bg);
	lv_style_set_pad_all(&nyx_st.win, 0);
	lv_style_set_pad_gap(&nyx_st.win, 0);

	_style_reset(&nyx_st.win_header);
	lv_style_set_bg_opa(&nyx_st.win_header, LV_OPA_COVER);
	lv_style_set_bg_color(&nyx_st.win_header, nyx_pal.bg);
	lv_style_set_pad_hor(&nyx_st.win_header, PAD_LARGE + 6);
	lv_style_set_pad_ver(&nyx_st.win_header, PAD_SMALL);
	lv_style_set_pad_column(&nyx_st.win_header, PAD_SMALL);
	lv_style_set_text_font(&nyx_st.win_header, &nyx_font_30);

	_style_reset(&nyx_st.win_footer);
	lv_style_set_bg_opa(&nyx_st.win_footer, LV_OPA_COVER);
	lv_style_set_bg_color(&nyx_st.win_footer, nyx_pal.bg);
	lv_style_set_pad_hor(&nyx_st.win_footer, PAD_LARGE + 6);
	lv_style_set_pad_ver(&nyx_st.win_footer, 0);
	lv_style_set_pad_column(&nyx_st.win_footer, PAD);
	lv_style_set_border_side(&nyx_st.win_footer, LV_BORDER_SIDE_TOP);
	lv_style_set_border_width(&nyx_st.win_footer, 1);
	lv_style_set_border_color(&nyx_st.win_footer, nyx_pal.bar);

	_style_reset(&nyx_st.win_content);
	lv_style_set_pad_hor(&nyx_st.win_content, PAD_LARGE);
	lv_style_set_pad_ver(&nyx_st.win_content, PAD);

	_style_reset(&s.tab_bar);
	lv_style_set_bg_opa(&s.tab_bar, LV_OPA_TRANSP);
	lv_style_set_pad_hor(&s.tab_bar, PAD_LARGE + 6);
	lv_style_set_pad_column(&s.tab_bar, 0);

	_style_reset(&s.tab_btn);
	lv_style_set_bg_opa(&s.tab_btn, LV_OPA_TRANSP);
	lv_style_set_bg_color(&s.tab_btn, nyx_pal.text);
	lv_style_set_radius(&s.tab_btn, 0);
	lv_style_set_text_color(&s.tab_btn, nyx_pal.text_dim);
	lv_style_set_border_side(&s.tab_btn, LV_BORDER_SIDE_BOTTOM);
	lv_style_set_border_width(&s.tab_btn, 3);
	lv_style_set_border_opa(&s.tab_btn, LV_OPA_TRANSP);
	lv_style_set_border_color(&s.tab_btn, nyx_pal.accent);
	lv_style_set_pad_ver(&s.tab_btn, 0);
	lv_style_set_pad_hor(&s.tab_btn, PAD_SMALL);

	_style_reset(&s.tab_btn_chk);
	lv_style_set_text_color(&s.tab_btn_chk, nyx_pal.accent);
	lv_style_set_border_opa(&s.tab_btn_chk, LV_OPA_COVER);

	_style_reset(&s.tab_btn_pr);
	lv_style_set_bg_opa(&s.tab_btn_pr, LV_OPA_10);

	_style_reset(&s.ta);
	lv_style_set_bg_opa(&s.ta, LV_OPA_COVER);
	lv_style_set_bg_color(&s.ta, nyx_pal.bg_dark);
	lv_style_set_radius(&s.ta, RADIUS);
	lv_style_set_pad_all(&s.ta, PAD_SMALL + 4);

	_style_reset(&s.ta_cursor);
	lv_style_set_border_color(&s.ta_cursor, nyx_pal.accent);
	lv_style_set_border_width(&s.ta_cursor, 2);
	lv_style_set_border_side(&s.ta_cursor, LV_BORDER_SIDE_LEFT);
	lv_style_set_anim_duration(&s.ta_cursor, 500);

	_style_reset(&s.table_cell);
	lv_style_set_border_width(&s.table_cell, 1);
	lv_style_set_border_color(&s.table_cell, nyx_pal.bar);
	lv_style_set_border_side(&s.table_cell, LV_BORDER_SIDE_BOTTOM);
	lv_style_set_pad_all(&s.table_cell, PAD_SMALL);

	_style_reset(&s.arc_indic);
	lv_style_set_arc_color(&s.arc_indic, nyx_pal.accent);
	lv_style_set_arc_width(&s.arc_indic, 6);
	lv_style_set_arc_rounded(&s.arc_indic, true);

	_style_reset(&s.line);
	lv_style_set_line_color(&s.line, nyx_pal.line);
	lv_style_set_line_width(&s.line, 1);

	_style_reset(&nyx_st.card);
	lv_style_set_bg_opa(&nyx_st.card, LV_OPA_COVER);
	lv_style_set_bg_color(&nyx_st.card, nyx_pal.bg_light);
	lv_style_set_radius(&nyx_st.card, RADIUS_LARGE);
	lv_style_set_pad_all(&nyx_st.card, PAD);

	_style_reset(&nyx_st.hint);
	lv_style_set_text_color(&nyx_st.hint, nyx_pal.text_dim);
	lv_style_set_text_letter_space(&nyx_st.hint, 0);
	lv_style_set_text_font(&nyx_st.hint, nyx_font_text);

	_style_reset(&nyx_st.hint_white);
	lv_style_set_text_color(&nyx_st.hint_white, nyx_pal.text);
	lv_style_set_text_letter_space(&nyx_st.hint_white, 0);
	lv_style_set_text_font(&nyx_st.hint_white, nyx_font_text);

	_style_reset(&nyx_st.mono);
	lv_style_set_text_color(&nyx_st.mono, lv_color_hex(0xD8D8D8));
	lv_style_set_text_font(&nyx_st.mono, nyx_font_code);
	lv_style_set_text_letter_space(&nyx_st.mono, 0);
	lv_style_set_text_line_space(&nyx_st.mono, 0);

	_style_reset(&nyx_st.title);
	lv_style_set_text_font(&nyx_st.title, &nyx_font_30);

	_style_reset(&nyx_st.flat_btn);
	lv_style_set_bg_opa(&nyx_st.flat_btn, LV_OPA_TRANSP);
	lv_style_set_bg_color(&nyx_st.flat_btn, nyx_pal.bg_light);
	lv_style_set_radius(&nyx_st.flat_btn, RADIUS);
	lv_style_set_shadow_width(&nyx_st.flat_btn, 0);

	_style_reset(&nyx_st.flat_btn_pr);
	lv_style_set_bg_opa(&nyx_st.flat_btn_pr, LV_OPA_COVER);

	_style_reset(&nyx_st.transp_btn);
	lv_style_set_bg_color(&nyx_st.transp_btn, lv_color_hex(0x444444));
	lv_style_set_bg_opa(&nyx_st.transp_btn, LV_OPA_50);

	_style_reset(&nyx_st.transp_btn_pr);
	lv_style_set_bg_color(&nyx_st.transp_btn_pr, lv_color_hex(0x888888));
	lv_style_set_bg_opa(&nyx_st.transp_btn_pr, LV_OPA_50);

	_style_reset(&nyx_st.sep_line);
	lv_style_set_line_color(&nyx_st.sep_line, nyx_pal.line);
	lv_style_set_line_width(&nyx_st.sep_line, 1);
}

static bool _parent_is(lv_obj_t *obj, const lv_obj_class_t *cls)
{
	lv_obj_t *parent = lv_obj_get_parent(obj);

	return parent && lv_obj_check_type(parent, cls);
}

static void _btn_styles(lv_obj_t *obj)
{
	lv_obj_add_style(obj, &s.btn, 0);
	lv_obj_add_style(obj, &s.transition, 0);
	lv_obj_add_style(obj, &s.btn_pr, LV_STATE_PRESSED);
	lv_obj_add_style(obj, &s.btn_chk, LV_STATE_CHECKED);
	lv_obj_add_style(obj, &s.disabled, LV_STATE_DISABLED);
}

static void _scrollbar_styles(lv_obj_t *obj)
{
	lv_obj_add_style(obj, &s.scrollbar, LV_PART_SCROLLBAR);
	lv_obj_add_style(obj, &s.scrollbar_scrolled, LV_PART_SCROLLBAR | LV_STATE_SCROLLED);
}

static void _theme_apply(lv_theme_t *th, lv_obj_t *obj)
{
	lv_obj_t *parent = lv_obj_get_parent(obj);

	lv_obj_add_style(obj, &s.focus_ring, LV_STATE_FOCUS_KEY);

	if (!parent)
	{
		lv_obj_add_style(obj, &s.scr, 0);
		_scrollbar_styles(obj);
		return;
	}

	if (lv_obj_check_type(obj, &lv_obj_class))
	{
		lv_obj_add_style(obj, &s.cont, 0);
		_scrollbar_styles(obj);

		if (_parent_is(obj, &lv_tabview_class) && lv_obj_get_index(obj) == 0)
			lv_obj_add_style(obj, &s.tab_bar, 0);

		return;
	}

	if (lv_obj_check_type(obj, &lv_button_class))
	{
		lv_obj_t *tv = lv_obj_get_parent(parent);
		if (tv && lv_obj_check_type(tv, &lv_tabview_class) && lv_obj_get_index(parent) == 0)
		{
			lv_obj_add_style(obj, &s.tab_btn, 0);
			lv_obj_add_style(obj, &s.transition, 0);
			lv_obj_add_style(obj, &s.tab_btn_chk, LV_STATE_CHECKED);
			lv_obj_add_style(obj, &s.tab_btn_pr, LV_STATE_PRESSED);
			return;
		}

		_btn_styles(obj);

		return;
	}

	if (lv_obj_check_type(obj, &lv_line_class))
	{
		lv_obj_add_style(obj, &s.line, 0);
		return;
	}

	if (lv_obj_check_type(obj, &lv_bar_class))
	{
		lv_obj_add_style(obj, &s.bar_bg, 0);
		lv_obj_add_style(obj, &s.accent_bg, LV_PART_INDICATOR);
		lv_obj_add_style(obj, &s.circle, LV_PART_INDICATOR);
		return;
	}

	if (lv_obj_check_type(obj, &lv_slider_class))
	{
		lv_obj_add_style(obj, &s.bar_bg, 0);
		lv_obj_add_style(obj, &s.disabled, LV_STATE_DISABLED);
		lv_obj_add_style(obj, &s.accent_bg, LV_PART_INDICATOR);
		lv_obj_add_style(obj, &s.circle, LV_PART_INDICATOR);
		lv_obj_add_style(obj, &s.knob, LV_PART_KNOB);
		lv_obj_add_style(obj, &s.transition, LV_PART_KNOB);
		lv_obj_add_style(obj, &s.knob_pr, LV_PART_KNOB | LV_STATE_PRESSED);
		return;
	}

	if (lv_obj_check_type(obj, &lv_switch_class))
	{
		lv_obj_add_style(obj, &s.bar_bg, 0);
		lv_obj_add_style(obj, &s.disabled, LV_STATE_DISABLED);
		lv_obj_add_style(obj, &s.circle, LV_PART_INDICATOR);
		lv_obj_add_style(obj, &s.transition, LV_PART_INDICATOR);
		lv_obj_add_style(obj, &s.accent_bg, LV_PART_INDICATOR | LV_STATE_CHECKED);
		lv_obj_add_style(obj, &s.knob, LV_PART_KNOB);
		lv_obj_add_style(obj, &s.sw_knob, LV_PART_KNOB);
		return;
	}

	if (lv_obj_check_type(obj, &lv_checkbox_class))
	{
		lv_obj_add_style(obj, &s.disabled, LV_STATE_DISABLED);
		lv_obj_add_style(obj, &s.cb_marker, LV_PART_INDICATOR);
		lv_obj_add_style(obj, &s.transition, LV_PART_INDICATOR);
		lv_obj_add_style(obj, &s.cb_marker_chk, LV_PART_INDICATOR | LV_STATE_CHECKED);
		lv_obj_add_style(obj, &s.btn_pr, LV_PART_INDICATOR | LV_STATE_PRESSED);
		return;
	}

	if (lv_obj_check_type(obj, &lv_dropdown_class))
	{
		_btn_styles(obj);
		return;
	}

	if (lv_obj_check_type(obj, &lv_dropdownlist_class))
	{
		lv_obj_add_style(obj, &s.dd_list, 0);
		_scrollbar_styles(obj);
		lv_obj_add_style(obj, &s.dd_sel, LV_PART_SELECTED | LV_STATE_CHECKED);
		lv_obj_add_style(obj, &s.btn_pr, LV_PART_SELECTED | LV_STATE_PRESSED);
		return;
	}

	if (lv_obj_check_type(obj, &lv_roller_class))
	{
		lv_obj_add_style(obj, &s.roller, 0);
		lv_obj_add_style(obj, &s.roller_sel, LV_PART_SELECTED);
		return;
	}

	if (lv_obj_check_type(obj, &lv_msgbox_class))
	{
		lv_obj_add_style(obj, &s.mbox, 0);
		return;
	}

	if (lv_obj_check_type(obj, &lv_msgbox_backdrop_class))
	{
		lv_obj_add_style(obj, &s.mbox_backdrop, 0);
		return;
	}

	if (lv_obj_check_type(obj, &lv_msgbox_header_class))
	{
		lv_obj_add_style(obj, &nyx_st.title, 0);
		lv_obj_add_style(obj, &s.mbox_header, 0);
		return;
	}

	if (lv_obj_check_type(obj, &lv_msgbox_footer_class))
	{
		lv_obj_add_style(obj, &s.mbox_footer, 0);
		return;
	}

	if (lv_obj_check_type(obj, &lv_msgbox_content_class))
	{
		lv_obj_add_style(obj, &s.mbox_content, 0);
		_scrollbar_styles(obj);
		return;
	}

	if (lv_obj_check_type(obj, &lv_msgbox_footer_button_class) || lv_obj_check_type(obj, &lv_msgbox_header_button_class))
	{
		_btn_styles(obj);
		lv_obj_add_style(obj, &s.mbox_btn, 0);
		lv_obj_add_style(obj, &s.mbox_btn_pr, LV_STATE_PRESSED);
		return;
	}

	if (lv_obj_check_type(obj, &lv_textarea_class))
	{
		lv_obj_add_style(obj, &s.ta, 0);
		_scrollbar_styles(obj);
		lv_obj_add_style(obj, &s.ta_cursor, LV_PART_CURSOR | LV_STATE_FOCUSED);
		return;
	}

	if (lv_obj_check_type(obj, &lv_table_class))
	{
		lv_obj_add_style(obj, &s.cont, 0);
		_scrollbar_styles(obj);
		lv_obj_add_style(obj, &s.table_cell, LV_PART_ITEMS);
		return;
	}

	if (lv_obj_check_type(obj, &lv_spinner_class) || lv_obj_check_type(obj, &lv_arc_class))
	{
		lv_obj_add_style(obj, &s.arc_indic, LV_PART_INDICATOR);
		return;
	}
}

lv_theme_t *nyx_theme_init(lv_display_t *disp, uint32_t bg_color, uint16_t hue, const nyx_theme_opts_t *opts)
{
	theme_bg_color = bg_color;
	nyx_corners = opts->corners;
	nyx_reduce_motion = opts->reduce_motion;
	high_contrast = opts->high_contrast;
	nyx_font_text = opts->large_text ? &nyx_font_24 : &nyx_font_20;
	nyx_font_code = opts->large_text ? &nyx_font_mono_24 : &nyx_font_mono;

	_palette_init(bg_color, hue);
	_styles_init();

	theme.disp = disp;
	theme.color_primary = nyx_pal.accent;
	theme.color_secondary = nyx_pal.orange;
	theme.font_small = nyx_font_text;
	theme.font_normal = nyx_font_text;
	theme.font_large = &nyx_font_30;
	theme.apply_cb = _theme_apply;

	return &theme;
}
