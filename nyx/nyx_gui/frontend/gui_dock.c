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
#include <display/dp.h>
#include <power/bm92t36.h>

#include "gui.h"
#include "gui_dock.h"
#include "../config.h"

#define DP_MAX_TRIES 10

static int dock_state = BM92T36_DOCK_NONE;
static u32 dp_tries;
static u32 dp_next;

static void _dock_poll(void *param)
{
	int state = bm92t36_dock_poll();
	u32 now = get_tmr_ms();

	if (state != dock_state)
	{
		dock_state = state;
		dp_tries = 0;
		dp_next = now;

		if (state != BM92T36_DOCK_DP_READY && state != BM92T36_DOCK_NEGOTIATING && dp_is_enabled())
			dp_end();
	}

	if (state != BM92T36_DOCK_DP_READY || now < dp_next)
		return;

	dp_next = now + 1000;

	// Retrain when a running link drops.
	if (dp_is_enabled())
	{
		if (!dp_link_ok())
		{
			dp_end();
			dp_tries = 0;
			dp_next = now;
		}

		return;
	}

	// Retry training up to DP_MAX_TRIES times, once per second.
	if (dp_tries >= DP_MAX_TRIES)
		return;
	dp_tries++;

	// The landscape GUI buffer scans out on the TV as is.
	dp_init(bm92t36_dock_lanes(), (void *)NYX_FB2_ADDRESS);
}

void nyx_dock_init()
{
	// T210B01 Lite has no video out over USB-C.
	if (fuse_read_hw_type() == FUSE_NX_HW_TYPE_HOAG)
		return;

	nyx_task_create(_dock_poll, 10, NULL);
}
