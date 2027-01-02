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

#ifndef _GUI_FILES_H_
#define _GUI_FILES_H_

#include <libs/lvgl/lvgl.h>

// On-screen keyboard that types into ta
lv_obj_t *nyx_keyboard_create(lv_obj_t *parent, lv_obj_t *ta);

// Text editor for a file on the SD card
lv_result_t nyx_edit_file(const char *path);

lv_result_t create_window_file_browser(lv_obj_t *btn);

/// Shows a 32-bit BMP scaled to fit, with an optional footer button.
void nyx_view_image(const char *path, const char *btn_text, nyx_action_t action);

/// Closes the image viewer from its footer button.
lv_result_t nyx_view_image_close(lv_obj_t *btn);

/// Reads the size of a 32-bit BMP. The SD card must be mounted.
bool nyx_bmp_size(const char *path, u32 *w, u32 *h);

#endif
