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
#include <power/bq24193.h>
#include <power/bm92t36.h>
#include <power/max17050.h>
#include <soc/i2c.h>
#include <soc/timer.h>

static char boot_entries[HEKATE_USB_ENTRIES_SZ];
static const u8 *screen_fb;
static u32 touch_x, touch_y;
static int touch_state = -1;
static u32 pad_buttons;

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

	if (!(offset & 3))
		for (u32 i = 3; i < len; i += 4)
			((u8 *)dst)[i] = 0xFF;

	return len;
}

void usb_hekate_set_touch(u32 x, u32 y, bool down)
{
	touch_x     = MIN(x, HEKATE_USB_SCREEN_W - 1);
	touch_y     = MIN(y, HEKATE_USB_SCREEN_H - 1);
	touch_state = down;
}

int usb_hekate_get_touch(u32 *x, u32 *y)
{
	int state = touch_state;

	*x = touch_x;
	*y = touch_y;
	if (!state)
		touch_state = -1;

	return state;
}

void usb_hekate_set_pad(u32 buttons)
{
	pad_buttons = buttons;
}

u32 usb_hekate_get_pad()
{
	return pad_buttons;
}

static char charger_text[160];

const char *usb_hekate_charger_text(u32 limit_idx)
{
	int volt = 0, curr = 0, avg = 0;

	if (limit_idx && limit_idx <= 8)
	{
		u8 reg = i2c_recv_byte(I2C_1, BQ24193_I2C_ADDR, BQ24193_InputSource);
		reg = (reg & ~BQ24193_INCONFIG_INLIMIT_MASK) | (limit_idx - 1);
		i2c_send_byte(I2C_1, BQ24193_I2C_ADDR, BQ24193_InputSource, reg);
		msleep(300);
	}

	charger_text[0] = 0;
	for (u32 reg = 0; reg <= 0x0A; reg++)
		s_printf(charger_text + strlen(charger_text), "%02X ", i2c_recv_byte(I2C_1, BQ24193_I2C_ADDR, reg));

	max17050_get_property(MAX17050_VCELL, &volt);
	max17050_get_property(MAX17050_Current, &curr);
	max17050_get_property(MAX17050_AvgCurrent, &avg);
	s_printf(charger_text + strlen(charger_text), "vcell=%d current=%d avg=%d\n", volt, curr, avg);

	return charger_text;
}

static const u8 typec_regs[] = {
	0x02, 0x03, 0x04, 0x06, 0x07, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D,
	0x1E, 0x1F, 0x26, 0x27, 0x2E, 0x2F, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F
};

static char typec_text[512];

const char *usb_hekate_typec_text()
{
	u8 buf[2];

	typec_text[0] = 0;
	for (u32 i = 0; i < ARRAY_SIZE(typec_regs); i++)
	{
		buf[0] = buf[1] = 0;
		if (!i2c_recv_buf_big(buf, 2, I2C_1, BM92T36_I2C_ADDR, typec_regs[i]))
			s_printf(typec_text + strlen(typec_text), "%02X:%02x%02x ", typec_regs[i], buf[1], buf[0]);
		else
			s_printf(typec_text + strlen(typec_text), "%02X:---- ", typec_regs[i]);
	}
	for (u32 reg = 0x28; reg <= 0x2B; reg += 3)
	{
		u8 pdo[5] = { 0 };
		if (!i2c_recv_buf_big(pdo, 5, I2C_1, BM92T36_I2C_ADDR, reg))
			s_printf(typec_text + strlen(typec_text), "%02X:%02x%02x%02x%02x(%d) ", reg, pdo[4], pdo[3], pdo[2], pdo[1], pdo[0]);
		else
			s_printf(typec_text + strlen(typec_text), "%02X:-------- ", reg);
	}
	s_printf(typec_text + strlen(typec_text), "\n");

	return typec_text;
}
