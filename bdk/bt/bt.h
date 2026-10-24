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

#ifndef _BT_H_
#define _BT_H_

#include <bt/bt_module.h>

#define BT_PAIRING_MAGIC 0x52504842 // "BHPR".

enum
{
	BT_ERR_NONE,
	BT_ERR_NO_CARD,
	BT_ERR_MODULE_LOAD,
	BT_ERR_MODULE_BAD,
	BT_ERR_PAIRING
};

// Pairing records of controllers paired to this console, plus its own address.
typedef struct _bt_pairing_t
{
	u32 magic;
	u32 count;
	u8  local_addr[6];
	u8  rsvd[2];
	bt_hci_key_t keys[BT_HCI_MAX_KEYS];
} bt_pairing_t;

int  bt_start(const bt_pairing_t *pairing);
void bt_set_pairing(const bt_pairing_t *pairing);
void bt_poll();
void bt_stop();
bool bt_is_running();
int  bt_get_error();

bt_hci_info_t *bt_get_info();
bt_hci_conn_t *bt_get_conns(u32 *count);

#endif
