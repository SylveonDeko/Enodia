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

#ifndef _NYX_THEME_H_
#define _NYX_THEME_H_

#include <libs/lvgl/lvgl.h>
#include "symbols.h"

#define COLOR_BG_BASE_MIN      0x0B0B0B
#define COLOR_BG_BASE_MAX      0xC7C7C7

#define COLOR_HOS_BG_DARKER    lv_color_hex(0x1B1B1B)
#define COLOR_HOS_BG_DARK      lv_color_hex(0x222222)
#define COLOR_HOS_BG           lv_color_hex(0x2D2D2D)
#define COLOR_HOS_BG_RGB       0x2D2D2D
#define COLOR_HOS_BG_LIGHT     lv_color_hex(0x3D3D3D)
#define COLOR_HOS_BG_LIGHTER   lv_color_hex(0x4D4D4D)

#define COLOR_DANGER           lv_color_hex(0xD6342C)
#define COLOR_DANGER_PR        lv_color_hex(0xA82820)
#define COLOR_DANGER_TEXT      lv_color_hex(0xFF6B60)

#define NYX_CORNERS_ROUNDED    0
#define NYX_CORNERS_SUBTLE     1
#define NYX_CORNERS_SQUARE     2

#define COLOR_HOS_TURQUOISE_EX(hue) ((hue) ? lv_color_hsv_to_rgb(hue, 100, 100) : lv_color_hsv_to_rgb(53, 8, 90))

LV_FONT_DECLARE(nyx_font_20)
LV_FONT_DECLARE(nyx_font_24)
LV_FONT_DECLARE(nyx_font_30)
LV_FONT_DECLARE(nyx_font_mono)
LV_FONT_DECLARE(nyx_font_mono_24)
LV_FONT_DECLARE(nyx_symbol_20)
LV_FONT_DECLARE(nyx_symbol_30)
LV_FONT_DECLARE(nyx_symbol_120)

typedef struct _nyx_palette_t
{
	lv_color_t accent;
	lv_color_t accent_dark;
	lv_color_t orange;
	lv_color_t text;
	lv_color_t text_dim;
	lv_color_t bg_dark;
	lv_color_t bg;
	lv_color_t bg_light;
	lv_color_t bg_lighter;
	lv_color_t bar;
	lv_color_t press;
	lv_color_t line;
} nyx_palette_t;

typedef struct _nyx_styles_t
{
	lv_style_t card;
	lv_style_t hint;
	lv_style_t hint_white;
	lv_style_t mono;
	lv_style_t title;
	lv_style_t flat_btn;
	lv_style_t flat_btn_pr;
	lv_style_t transp_btn;
	lv_style_t transp_btn_pr;
	lv_style_t sep_line;
	lv_style_t win;
	lv_style_t win_header;
	lv_style_t win_footer;
	lv_style_t win_content;
	lv_style_t list;
	lv_style_t list_btn;
	lv_style_t list_btn_pr;
	lv_style_t list_btn_chk;
	lv_style_t list_text;
} nyx_styles_t;

extern uint32_t theme_bg_color;
extern uint32_t nyx_corners;
extern bool nyx_reduce_motion;
extern const lv_font_t *nyx_font_text;
extern const lv_font_t *nyx_font_code;
extern nyx_palette_t nyx_pal;
extern nyx_styles_t nyx_st;

// Builds the palette from the background base color (0: default dark) and accent hue (0: default teal)
typedef struct _nyx_theme_opts_t
{
	uint32_t corners;
	bool large_text;
	bool high_contrast;
	bool reduce_motion;
} nyx_theme_opts_t;

lv_theme_t *nyx_theme_init(lv_display_t *disp, uint32_t bg_color, uint16_t hue, const nyx_theme_opts_t *opts);

// Scales a corner radius to the chosen corner style
int32_t nyx_radius(int32_t r);

#endif
