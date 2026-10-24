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

#include "bt_hci.h"
#include <module.h>
#include <input/joycon.h>
#include <mem/heap.h>
#include <soc/clock.h>
#include <soc/gpio.h>
#include <soc/pinmux.h>
#include <soc/timer.h>
#include <soc/uart.h>

static bt_mod_t *host;

void uart_init(u32 idx, u32 baud, u32 mode)           { host->uart_init(idx, baud, mode); }
void uart_send(u32 idx, const u8 *buf, u32 len)       { host->uart_send(idx, buf, len); }
u32  uart_recv(u32 idx, u8 *buf, u32 len)             { return host->uart_recv(idx, buf, len); }
void clock_enable_uart(u32 idx)                       { host->clock_enable_uart(idx); }
void clock_disable_uart(u32 idx)                      { host->clock_disable_uart(idx); }
void pinmux_config_uart(u32 idx)                      { host->pinmux_config_uart(idx); }
void gpio_config(u32 port, u32 pins, int mode)        { host->gpio_config(port, pins, mode); }
void gpio_output_enable(u32 port, u32 pins, int en)   { host->gpio_output_enable(port, pins, en); }
void gpio_write(u32 port, u32 pins, int high)         { host->gpio_write(port, pins, high); }
u32  get_tmr_ms()                                     { return host->get_tmr_ms(); }
void *malloc(u32 size)                                { return host->malloc(size); }
void free(void *buf)                                  { host->free(buf); }
void jc_bt_input(u8 type, const u8 *rpt, u32 len)     { host->jc_bt_input(type, rpt, len); }
bool jc_is_attached(u8 type)                          { return host->jc_is_attached(type); }

void *memcpy(void *dst, const void *src, size_t len)
{
	u8 *d = dst;
	const u8 *s = src;

	while (len--)
		*d++ = *s++;

	return dst;
}

void *memmove(void *dst, const void *src, size_t len)
{
	u8 *d = dst;
	const u8 *s = src;

	if (d < s)
		return memcpy(dst, src, len);

	while (len--)
		d[len] = s[len];

	return dst;
}

void *memset(void *dst, int val, size_t len)
{
	u8 *d = dst;

	while (len--)
		*d++ = val;

	return dst;
}

int memcmp(const void *a, const void *b, size_t len)
{
	const u8 *x = a, *y = b;

	for (; len; len--, x++, y++)
		if (*x != *y)
			return *x - *y;

	return 0;
}

void bt_mod_entry(bt_mod_t *mod, bdk_params_t *bp)
{
	if (mod->magic != BT_MOD_MAGIC)
		return;

	host = mod;

	mod->start      = bt_hci_start;
	mod->set_keys   = bt_hci_set_keys;
	mod->poll       = bt_hci_poll;
	mod->stop       = bt_hci_stop;
	mod->info       = &bt_hci_info;
	mod->conns      = bt_hci_conns;
	mod->conn_count = ARRAY_SIZE(bt_hci_conns);
}
