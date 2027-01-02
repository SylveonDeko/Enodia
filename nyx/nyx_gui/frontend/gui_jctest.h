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

#ifndef _GUI_JCTEST_H_
#define _GUI_JCTEST_H_

#include <libs/lvgl/lvgl.h>

/// Set while the controller test is open so buttons and sticks do not drive the UI.
extern bool nyx_pad_test_active;

lv_result_t create_window_jc_test(lv_obj_t *btn);

#endif
