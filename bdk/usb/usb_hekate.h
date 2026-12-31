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

#ifndef _USB_HEKATE_H_
#define _USB_HEKATE_H_

#include <utils/types.h>

#define SC_HEKATE_INFO        0xC0
#define SC_HEKATE_TEXT        0xC1
#define SC_HEKATE_CTRL        0xC2
#define SC_HEKATE_HASH        0xC3
#define SC_HEKATE_ENTRIES     0xC4
#define SC_HEKATE_SCREEN      0xC5
#define SC_HEKATE_TOUCH       0xC6
#define SC_HEKATE_PAD         0xC7
#define SC_HEKATE_CHARGER     0xC8
#define SC_HEKATE_TYPEC       0xC9

#define HEKATE_USB_PROTO      3
#define HEKATE_USB_TEXT_MAX   256
#define HEKATE_USB_ENTRIES_SZ 4096
#define HEKATE_USB_SCREEN_W   1280
#define HEKATE_USB_SCREEN_H   720
#define HEKATE_USB_SCREEN_SZ  (HEKATE_USB_SCREEN_W * HEKATE_USB_SCREEN_H * 4)

#define HEKATE_USB_LUN_NONE   0xFFFFFFFF
#define HEKATE_USB_UMS_RO     BIT(7)

typedef struct _usb_hekate_info_t
{
	char magic[4];
	u32  proto;
	u32  nyx_ver;
	u32  soc;
	u32  lun_type;
	u32  lun_partition;
	u32  lun_sectors;
	u32  lun_ro;
	u32  sd_sectors;
	u32  emmc_sectors;
	u32  emmc_serial;
} usb_hekate_info_t;

void usb_hekate_info_fill(usb_hekate_info_t *info, u32 lun_type, u32 lun_partition, u32 lun_sectors, u32 lun_ro);
void usb_hekate_scan_boot_entries();
void usb_hekate_clear_boot_entries();
const char *usb_hekate_boot_entries();
bool usb_hekate_action_valid(u32 action, u32 arg);
void usb_hekate_set_screen(const void *fb);
u32  usb_hekate_screen_copy(void *dst, u32 offset, u32 len);
const char *usb_hekate_charger_text(u32 limit_idx);
const char *usb_hekate_typec_text();
//! Injected touch from the host. Returns -1 when idle, 1 while pressed and 0 once on release.
void usb_hekate_set_touch(u32 x, u32 y, bool down);
int  usb_hekate_get_touch(u32 *x, u32 *y);
//! Joy-Con buttons held from the host, in the joycon report layout.
void usb_hekate_set_pad(u32 buttons);
u32  usb_hekate_get_pad();

#endif
