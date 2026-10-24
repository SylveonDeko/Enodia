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

#ifndef _BT_HCI_H_
#define _BT_HCI_H_

#include <bt/bt_module.h>

extern bt_hci_info_t bt_hci_info;
extern bt_hci_conn_t bt_hci_conns[BT_HCI_MAX_CONNS];

int  bt_hci_start(const u8 *local_addr, const bt_hci_key_t *keys, u32 count, const u8 *patch, u32 patch_size);
void bt_hci_set_keys(const bt_hci_key_t *keys, u32 count);
void bt_hci_poll();
void bt_hci_stop();

#endif
