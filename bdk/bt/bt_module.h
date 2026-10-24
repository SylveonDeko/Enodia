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

#ifndef _BT_MODULE_H_
#define _BT_MODULE_H_

#include <utils/types.h>

#define BT_MOD_MAGIC    0x31445442 // "BTD1".

#define BT_HCI_MAX_KEYS  20
#define BT_HCI_MAX_CONNS 4

enum
{
	BT_HCI_PATCH_NONE,
	BT_HCI_PATCH_LOADING,
	BT_HCI_PATCH_LOADED,
	BT_HCI_PATCH_FAILED
};

// Addresses are in HCI order, least significant byte first.
typedef struct _bt_hci_key_t
{
	u8 addr[6];
	u8 key[16];
	u8 type;
} bt_hci_key_t;

typedef struct _bt_hci_chan_t
{
	u16  lcid;
	u16  rcid;
	bool cfg_in;
	bool cfg_out;
} bt_hci_chan_t;

typedef struct _bt_hci_conn_t
{
	bool active;
	u16  handle;
	u8   addr[6];
	u8   type;
	u8   ident;
	u8   timer;
	u8   hid_state;
	bool encrypted;
	bool closing;
	bt_hci_chan_t ctrl;
	bt_hci_chan_t intr;
	u32  rpt_count;
	u32  rpt_len;
	u8   rpt[64];
} bt_hci_conn_t;

typedef struct _bt_hci_info_t
{
	bool running;
	u8   hci_ver;
	u8   lmp_ver;
	u16  hci_rev;
	u16  manufacturer;
	u16  lmp_subver;
	u8   addr[6];
	bool ready;
	u8   patch;
} bt_hci_info_t;

// Filled by the host before the module entry runs, then by the module.
typedef struct _bt_mod_t
{
	u32 magic;

	void  (*uart_init)(u32 idx, u32 baud, u32 mode);
	void  (*uart_send)(u32 idx, const u8 *buf, u32 len);
	u32   (*uart_recv)(u32 idx, u8 *buf, u32 len);
	void  (*clock_enable_uart)(u32 idx);
	void  (*clock_disable_uart)(u32 idx);
	void  (*pinmux_config_uart)(u32 idx);
	void  (*gpio_config)(u32 port, u32 pins, int mode);
	void  (*gpio_output_enable)(u32 port, u32 pins, int enable);
	void  (*gpio_write)(u32 port, u32 pins, int high);
	u32   (*get_tmr_ms)();
	void *(*malloc)(u32 size);
	void  (*free)(void *buf);
	void  (*jc_bt_input)(u8 type, const u8 *rpt, u32 len);
	bool  (*jc_is_attached)(u8 type);

	int  (*start)(const u8 *local_addr, const bt_hci_key_t *keys, u32 count, const u8 *patch, u32 patch_size);
	void (*set_keys)(const bt_hci_key_t *keys, u32 count);
	void (*poll)();
	void (*stop)();
	bt_hci_info_t *info;
	bt_hci_conn_t *conns;
	u32            conn_count;
} bt_mod_t;

#endif
