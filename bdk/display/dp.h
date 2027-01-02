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

#ifndef _DP_H_
#define _DP_H_

#include <utils/types.h>

#define DP_WIDTH  1280
#define DP_HEIGHT 720

enum { DP_MODE_1080P = 0, DP_MODE_720P, DP_MODE_MAX };

// External DisplayPort output on SOR1, driven by display controller B
// The AUX channel stays up between links
int  dp_aux_start();
bool dp_hpd();
int  dp_init(u32 max_lanes, void *fb);
void dp_set_framebuffer(void *fb);
void dp_stop();
void dp_end();
bool dp_is_enabled();
bool dp_link_ok();
// Output mode for the next dp_init
void dp_set_mode(u32 idx);

#endif
