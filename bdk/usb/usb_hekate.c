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

#include <usb/usbd.h>
#include <usb/usb_hekate.h>
#include <soc/hw_init.h>
#include <soc/t210.h>
#include <storage/emmc.h>
#include <storage/sd.h>
#include <utils/ini.h>
#include <utils/sprintf.h>

static char boot_entries[HEKATE_USB_ENTRIES_SZ];
static const u8 *screen_fb;

void usb_hekate_info_fill(usb_hekate_info_t *info, u32 lun_type, u32 lun_partition, u32 lun_sectors, u32 lun_ro)
{
	memset(info, 0, sizeof(usb_hekate_info_t));
	memcpy(info->magic, "HKUS", 4);
	info->proto = HEKATE_USB_PROTO;
#ifdef NYX_VER_MJ
	info->nyx_ver = (NYX_VER_MJ << 24) | (NYX_VER_MN << 16) | (NYX_VER_HF << 8) | NYX_VER_RL;
#endif
	info->soc           = hw_get_chip_id() == GP_HIDREV_MAJOR_T210B01;
	info->lun_type      = lun_type;
	info->lun_partition = lun_partition;
	info->lun_sectors   = lun_sectors;
	info->lun_ro        = lun_ro;
	info->sd_sectors    = sd_storage.initialized ? sd_storage.sec_cnt : 0;
	info->emmc_sectors  = emmc_storage.initialized ? emmc_storage.sec_cnt : 0;
	info->emmc_serial   = emmc_storage.initialized ? emmc_storage.cid.serial : 0;
}

static void _scan_ini(const char *path, bool is_dir, char tag)
{
	LIST_INIT(ini_sections);
	u32 len = strlen(boot_entries);
	u32 idx = 1;

	if (ini_parse(&ini_sections, path, is_dir))
		return;

	LIST_FOREACH_ENTRY(ini_sec_t, ini_sec, &ini_sections, link)
	{
		if (!strcmp(ini_sec->name, "config") || ini_sec->type != INI_CHOICE)
			continue;

		u32 need = strlen(ini_sec->name) + 8;
		if (len + need >= HEKATE_USB_ENTRIES_SZ)
			break;

		s_printf(boot_entries + len, "%c%d %s\n", tag, idx, ini_sec->name);
		len += strlen(boot_entries + len);
		idx++;
	}

	ini_free(&ini_sections);
}

void usb_hekate_scan_boot_entries()
{
	boot_entries[0] = 0;
	_scan_ini("bootloader/hekate_ipl.ini", false, 'M');
	_scan_ini("bootloader/ini", true, 'I');
}

void usb_hekate_clear_boot_entries()
{
	boot_entries[0] = 0;
}

const char *usb_hekate_boot_entries()
{
	return boot_entries;
}

bool usb_hekate_action_valid(u32 action, u32 arg)
{
	if (action <= UMS_ACTION_NONE || action > UMS_ACTION_RELOAD)
		return false;

	// Mariko has no RCM.
	if (action == UMS_ACTION_REBOOT_RCM && hw_get_chip_id() == GP_HIDREV_MAJOR_T210B01)
		return false;

	if (action == UMS_ACTION_UMS && (arg & ~HEKATE_USB_UMS_RO) > NYX_UMS_EMUMMC_GPP)
		return false;

	return true;
}

void usb_hekate_set_screen(const void *fb)
{
	screen_fb = fb;
}

u32 usb_hekate_screen_copy(void *dst, u32 offset, u32 len)
{
	if (!screen_fb || offset >= HEKATE_USB_SCREEN_SZ)
		return 0;

	len = MIN(len, HEKATE_USB_SCREEN_SZ - offset);
	memcpy(dst, screen_fb + offset, len);

	return len;
}
