/*
 * Copyright (c) 2018 CTCaer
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

#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888

#define LV_USE_STDLIB_MALLOC  LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_STRING  LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_BUILTIN
#define LV_MEM_SIZE           0x4600000
#define LV_MEM_ADR            0xF1400000

#define LV_STDBOOL_INCLUDE    "utils/types.h"

#define LV_USE_OS             LV_OS_NONE

#define LV_DEF_REFR_PERIOD    16
#define LV_DPI_DEF            100

#define LV_DRAW_BUF_ALIGN     64

#define LV_DRAW_LAYER_SIMPLE_BUF_SIZE (512 * 1024)

#define LV_USE_DRAW_SW                           1
#define LV_USE_DRAW_SW_ASM                       LV_DRAW_SW_ASM_NEON
#define LV_DRAW_SW_SUPPORT_RGB565                0
#define LV_DRAW_SW_SUPPORT_RGB565_SWAPPED        0
#define LV_DRAW_SW_SUPPORT_RGB565A8              0
#define LV_DRAW_SW_SUPPORT_RGB888                0
#define LV_DRAW_SW_SUPPORT_XRGB8888              1
#define LV_DRAW_SW_SUPPORT_ARGB8888              1
#define LV_DRAW_SW_SUPPORT_ARGB8888_PREMULTIPLIED 0
#define LV_DRAW_SW_SUPPORT_L8                    0
#define LV_DRAW_SW_SUPPORT_AL88                  0
#define LV_DRAW_SW_SUPPORT_A8                    1
#define LV_DRAW_SW_SUPPORT_I1                    0
#define LV_DRAW_SW_SHADOW_CACHE_SIZE             8
#define LV_DRAW_SW_CIRCLE_CACHE_SIZE             8

#define LV_USE_LOG            0

#define LV_USE_OBSERVER       0

#define LV_FONT_MONTSERRAT_14   0
#define LV_USE_FONT_COMPRESSED  1
#define LV_USE_FONT_PLACEHOLDER 0
#define LV_FONT_CUSTOM_DECLARE  LV_FONT_DECLARE(nyx_font_20) LV_FONT_DECLARE(nyx_font_30) LV_FONT_DECLARE(nyx_font_mono)
#define LV_FONT_DEFAULT         &nyx_font_20
#define LV_TEXT_RECOLOR_REMAP   nyx_recolor_remap

#define LV_WIDGETS_HAS_DEFAULT_VALUE 0

#define LV_USE_ANIMIMG        0
#define LV_USE_ARCLABEL       0
#define LV_USE_CALENDAR       0
#define LV_USE_CANVAS         0
#define LV_USE_CHART          0
#define LV_USE_IMAGEBUTTON    0
#define LV_USE_KEYBOARD       0
#define LV_USE_LED            0
#define LV_USE_MENU           0
#define LV_USE_SCALE          0
#define LV_USE_SPAN           0
#define LV_USE_SPINBOX        0
#define LV_USE_TILEVIEW       0

#define LV_USE_THEME_SIMPLE   0
#define LV_USE_THEME_MONO     0

#endif
