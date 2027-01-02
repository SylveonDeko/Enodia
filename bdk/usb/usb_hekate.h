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
#define SC_HEKATE_TIME        0xCA
#define SC_HEKATE_FILE        0xCB

#define HEKATE_FILE_OPEN_WRITE 1
#define HEKATE_FILE_WRITE      2
#define HEKATE_FILE_OPEN_READ  3
#define HEKATE_FILE_READ       4
#define HEKATE_FILE_CLOSE      5
#define HEKATE_FILE_MKDIR      6
#define HEKATE_FILE_SIZE       7

#define HEKATE_USB_PROTO      4
#define HEKATE_USB_TEXT_MAX   256
#define HEKATE_USB_PATH_MAX   256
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
// Injected touch from the host
void usb_hekate_set_touch(u32 x, u32 y, bool down);
int  usb_hekate_get_touch(u32 *x, u32 *y);
// Joy-Con buttons held from the host, in the joycon report layout
void usb_hekate_set_pad(u32 buttons);
u32  usb_hekate_get_pad();
// Local time from the host, taken once by Nyx
void usb_hekate_set_time(u32 epoch);
bool usb_hekate_take_time(u32 *epoch);
// One SD file open at a time for host transfers
int  usb_hekate_file_open(const char *path, bool write, u32 size);
int  usb_hekate_file_write(const void *buf, u32 len);
int  usb_hekate_file_read(void *buf, u32 len, u32 *got);
u64  usb_hekate_file_size();
void usb_hekate_file_close();
int  usb_hekate_mkdir(const char *path);

#endif
