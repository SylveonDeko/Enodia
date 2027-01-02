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

#define DP_MAX_TRIES   5
#define HPD_SETTLE_MS  200
#define HPD_LOST_POLLS 3

static int dock_state = BM92T36_DOCK_NONE;
static u32 dp_tries;
static u32 dp_next;
static u32 link_check;
static u32 hpd_since;
static u32 hpd_low;

static void _dock_poll(void *param)
{
	int state = bm92t36_dock_poll();
	u32 now = get_tmr_ms();

	if (state != dock_state)
	{
		dock_state = state;
		dp_tries  = 0;
		hpd_since = 0;
		hpd_low   = 0;
		dp_next   = now;

		if (state != BM92T36_DOCK_DP_READY)
			dp_end();
	}

	if (state != BM92T36_DOCK_DP_READY || now < dp_next)
		return;

	dp_next = now + 100;

	if (dp_aux_start())
	{
		dp_next = now + 1000;
		return;
	}

	if (!dp_hpd())
	{
		hpd_since = 0;
		if (++hpd_low >= HPD_LOST_POLLS)
		{
			if (dp_is_enabled())
				dp_stop();
			dp_tries = 0;
		}

		return;
	}

	hpd_low = 0;
	if (!hpd_since)
		hpd_since = now;

	if (dp_is_enabled())
	{
		if (now >= link_check)
		{
			link_check = now + 1000;
			if (!dp_link_ok())
			{
				dp_stop();
				dp_tries = 0;
			}
		}

		return;
	}

	if (now - hpd_since < HPD_SETTLE_MS || dp_tries >= DP_MAX_TRIES)
		return;
	dp_tries++;

	dp_set_mode(n_cfg.tv_mode);
	if (dp_init(bm92t36_dock_lanes(), (void *)NYX_FB2_ADDRESS))
		dp_next = now + 1000;
	else
		link_check = now + 1000;
}

void nyx_dock_init()
{
	if (fuse_read_hw_type() == FUSE_NX_HW_TYPE_HOAG)
		return;

	nyx_task_create(_dock_poll, 10, NULL);
}

void nyx_dock_restart()
{
	if (dp_is_enabled())
		dp_stop();
	dp_tries = 0;
	dp_next = get_tmr_ms();
}
