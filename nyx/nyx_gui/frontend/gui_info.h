/*
 * Copyright (c) 2018-2021 CTCaer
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

#ifndef _GUI_INFO_H_
#define _GUI_INFO_H_

#include <libs/lvgl/lvgl.h>

void create_tab_info(lv_obj_t *parent);
int  dump_cal0();
/// Opens the KFuses dump window
lv_result_t create_window_kfuse_dump(lv_obj_t *btn);
/// Asks to launch Lockpick RCM
lv_result_t create_mbox_lockpick(lv_obj_t *btn);
/// True when a new enough Lockpick_RCM.bin is on the SD card
bool lockpick_exists_check();

#endif
