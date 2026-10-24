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

#include "bt.h"
#include <ianos/ianos.h>
#include <input/joycon.h>
#include <mem/heap.h>
#include <soc/clock.h>
#include <soc/gpio.h>
#include <soc/pinmux.h>
#include <soc/timer.h>
#include <soc/uart.h>
#include <storage/sd.h>

#ifdef __aarch64__
#define BT_MODULE_PATH "bootloader/sys/libsys_bt64.bso"
#else
#define BT_MODULE_PATH "bootloader/sys/libsys_bt.bso"
#endif
#define BT_PATCH_PATH  "bootloader/sys/bcm4356.hcd"

static bt_mod_t bt_mod;
static bool bt_loaded;
static int  bt_error;

static bool _bt_load()
{
	if (bt_loaded)
		return true;

	if (!sd_get_card_mounted())
	{
		bt_error = BT_ERR_NO_CARD;
		return false;
	}

	memset(&bt_mod, 0, sizeof(bt_mod));
	bt_mod.magic              = BT_MOD_MAGIC;
	bt_mod.uart_init          = uart_init;
	bt_mod.uart_send          = uart_send;
	bt_mod.uart_recv          = uart_recv;
	bt_mod.clock_enable_uart  = clock_enable_uart;
	bt_mod.clock_disable_uart = clock_disable_uart;
	bt_mod.pinmux_config_uart = pinmux_config_uart;
	bt_mod.gpio_config        = gpio_config;
	bt_mod.gpio_output_enable = gpio_output_enable;
	bt_mod.gpio_write         = gpio_write;
	bt_mod.get_tmr_ms         = get_tmr_ms;
	bt_mod.malloc             = malloc;
	bt_mod.free               = free;
	bt_mod.jc_bt_input        = jc_bt_input;
	bt_mod.jc_is_attached     = jc_is_attached;

	// The module stays resident for the session.
	if (!ianos_static_module(BT_MODULE_PATH, &bt_mod))
	{
		bt_error = BT_ERR_MODULE_LOAD;
		return false;
	}

	if (!bt_mod.start)
	{
		bt_error = BT_ERR_MODULE_BAD;
		return false;
	}

	bt_loaded = true;

	return true;
}

int bt_start(const bt_pairing_t *pairing)
{
	if (!pairing || pairing->magic != BT_PAIRING_MAGIC)
	{
		bt_error = BT_ERR_PAIRING;
		return 1;
	}

	if (!_bt_load())
		return 1;

	bt_error = BT_ERR_NONE;

	// Load the optional firmware patch.
	u32 patch_size = 0;
	u8 *patch = sd_file_read(BT_PATCH_PATH, &patch_size);

	bt_mod.start(pairing->local_addr, pairing->keys, pairing->count, patch, patch_size);
	free(patch);

	return 0;
}

void bt_set_pairing(const bt_pairing_t *pairing)
{
	if (bt_loaded && pairing && pairing->magic == BT_PAIRING_MAGIC)
		bt_mod.set_keys(pairing->keys, pairing->count);
}

void bt_poll()
{
	if (bt_loaded)
		bt_mod.poll();
}

void bt_stop()
{
	if (bt_loaded)
		bt_mod.stop();
}

bool bt_is_running()
{
	return bt_loaded && bt_mod.info->running;
}

int bt_get_error()
{
	return bt_error;
}

bt_hci_info_t *bt_get_info()
{
	return bt_loaded ? bt_mod.info : NULL;
}

bt_hci_conn_t *bt_get_conns(u32 *count)
{
	*count = bt_loaded ? bt_mod.conn_count : 0;

	return bt_loaded ? bt_mod.conns : NULL;
}
