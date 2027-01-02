/*
 * Copyright (c) 2018 naehrwert
 * Copyright (c) 2018-2026 CTCaer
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

#include <stdlib.h>
#include <string.h>

#include <bdk.h>
#include <usb/usb_hekate.h>

#include "gui.h"
#include "gui_tools.h"
#include "gui_info.h"
#include "gui_bootcheck.h"
#include "gui_files.h"
#include "gui_tools_partition_manager.h"
#include "gui_emmc_tools.h"
#include "fe_emummc_tools.h"
#include "../config.h"
#include "../hos/pkg1.h"
#include "../hos/pkg2.h"
#include "../hos/hos.h"
#include <libs/compr/blz.h>
#include <libs/fatfs/ff.h>

lv_obj_t *ums_mbox;

static bool usb_msc_emmc_read_only;

static void _run_ums_type(u8 type);

extern char *emmcsn_path_impl(char *path, char *sub_dir, char *filename, sdmmc_storage_t *storage);

bool get_set_autorcm_status(bool toggle)
{
	u32 sector;
	u8 corr_mod0, mod1;
	bool enabled = false;

	if (h_cfg.t210b01)
		return false;

	emmc_initialize(false);

	u8 *tempbuf = malloc(0x200);
	emmc_set_partition(EMMC_BOOT0);
	sdmmc_storage_read(&emmc_storage, 0x200 / EMMC_BLOCKSIZE, 1, tempbuf);

	// Get the correct RSA modulus byte masks.
	nx_emmc_get_autorcm_masks(&corr_mod0, &mod1);

	// Check if 2nd byte of modulus is correct.
	if (tempbuf[0x11] != mod1)
		goto out;

	if (tempbuf[0x10] != corr_mod0)
		enabled = true;

	// Toggle autorcm status if requested.
	if (toggle)
	{
		// Iterate BCTs.
		for (u32 i = 0; i < 4; i++)
		{
			sector = (0x200 + (0x4000 * i)) / EMMC_BLOCKSIZE; // 0x4000 bct + 0x200 offset.
			sdmmc_storage_read(&emmc_storage, sector, 1, tempbuf);

			if (!enabled)
				tempbuf[0x10] = 0;
			else
				tempbuf[0x10] = corr_mod0;
			sdmmc_storage_write(&emmc_storage, sector, 1, tempbuf);
		}
		enabled = !enabled;
	}

	// Check if RCM is patched and protect from a possible brick.
	if (enabled && h_cfg.rcm_patched && hw_get_chip_id() != GP_HIDREV_MAJOR_T210B01)
	{
		// Iterate BCTs.
		for (u32 i = 0; i < 4; i++)
		{
			sector = (0x200 + (0x4000 * i)) / EMMC_BLOCKSIZE; // 0x4000 bct + 0x200 offset.
			sdmmc_storage_read(&emmc_storage, sector, 1, tempbuf);

			// Check if 2nd byte of modulus is correct.
			if (tempbuf[0x11] != mod1)
				continue;

			// If AutoRCM is enabled, disable it.
			if (tempbuf[0x10] != corr_mod0)
			{
				tempbuf[0x10] = corr_mod0;

				sdmmc_storage_write(&emmc_storage, sector, 1, tempbuf);
			}
		}

		enabled = false;
	}

out:
	free(tempbuf);
	emmc_end();

	h_cfg.autorcm_enabled = enabled;

	return enabled;
}

static lv_result_t _create_mbox_autorcm_status(lv_obj_t *btn)
{
	static const char * mbox_btn_map[] = { "\251", "\222OK", "\251", "" };

	bool enabled = get_set_autorcm_status(true);

	if (enabled)
	{
		nyx_mbox_create(
			"AutoRCM is now #C7EA46 ENABLED!#\n\n"
			"You can now automatically enter RCM by only pressing #FF8000 POWER#.\n"
			"Use the AutoRCM button here again if you want to remove it later on.",
			mbox_btn_map, NULL, LV_HOR_RES / 9 * 5);
	}
	else
	{
		nyx_mbox_create(
			"AutoRCM is now #FF8000 DISABLED!#\n\n"
			"The boot process is now normal and you need the #FF8000 VOL+# + #FF8000 HOME# (jig) combo to enter RCM.\n",
			mbox_btn_map, NULL, LV_HOR_RES / 9 * 5);
	}

	lv_obj_set_checked(btn, enabled);
	nyx_generic_onoff_toggle(btn);

	return LV_RESULT_OK;
}

static lv_result_t _create_mbox_hid(usb_ctxt_t *usbs)
{
	static const char *mbox_btn_map_dis[] = { "\251", "\262Close", "\251", "" };
	static const char *mbox_btn_map[] = { "\251", "\222Close", "\251", "" };

	char *txt_buf = malloc(SZ_4K);

	s_printf(txt_buf, "#FF8000 HID Emulation#\n\n#C7EA46 Device:# ");

	if (usbs->type == USB_HID_GAMEPAD)
		strcat(txt_buf, "Gamepad");
	else
		strcat(txt_buf, "Touchpad");

	lv_obj_t *mbox = nyx_mbox_create(txt_buf, NULL, NULL, LV_HOR_RES / 9 * 5);
	free(txt_buf);

	lv_obj_t *lbl_status = nyx_label_create(nyx_mbox_get_content(mbox), " ");
	usbs->label = (void *)lbl_status;

	lv_obj_t *lbl_tip = nyx_hint_create(nyx_mbox_get_content(mbox),
		"Note: To end it, press #C7EA46 L3# + #C7EA46 HOME# or remove the cable.");
	lv_obj_set_style_text_align(lbl_tip, LV_TEXT_ALIGN_CENTER, 0);

	nyx_mbox_add_btns(mbox, mbox_btn_map_dis, NULL);
	manual_system_maintenance(true);

	nyx_usb_ctrl_stop();
	usb_device_gadget_hid(usbs);
	nyx_usb_ctrl_start();

	nyx_mbox_add_btns(mbox, mbox_btn_map, NULL);

	return LV_RESULT_OK;
}

static lv_result_t _create_mbox_ums(usb_ctxt_t *usbs)
{
	static const char *mbox_btn_map_dis[] = { "\251", "\262Close", "\251", "" };
	static const char *mbox_btn_map[] = { "\251", "\222Close", "\251", "" };

	char *txt_buf = malloc(SZ_4K);

	s_printf(txt_buf, "#FF8000 USB Mass Storage#\n\n#C7EA46 Device:# ");

	if (usbs->type == MMC_SD)
	{
		switch (usbs->partition)
		{
		case 0:
			strcat(txt_buf, "SD Card");
			break;
		case EMMC_GPP + 1:
			strcat(txt_buf, "emuMMC GPP");
			break;
		case EMMC_BOOT0 + 1:
			strcat(txt_buf, "emuMMC BOOT0");
			break;
		case EMMC_BOOT1 + 1:
			strcat(txt_buf, "emuMMC BOOT1");
			break;
		}
	}
	else
	{
		switch (usbs->partition)
		{
		case EMMC_GPP + 1:
			strcat(txt_buf, "eMMC GPP");
			break;
		case EMMC_BOOT0 + 1:
			strcat(txt_buf, "eMMC BOOT0");
			break;
		case EMMC_BOOT1 + 1:
			strcat(txt_buf, "eMMC BOOT1");
			break;
		}
	}

	lv_obj_t *mbox = nyx_mbox_create(txt_buf, NULL, NULL, LV_HOR_RES / 9 * 5);
	free(txt_buf);

	lv_obj_t *lbl_status = nyx_label_create(nyx_mbox_get_content(mbox), " ");
	usbs->label = (void *)lbl_status;

	lv_obj_t *lbl_tip = nyx_hint_create(nyx_mbox_get_content(mbox), NULL);
	if (!usbs->ro)
	{
		if (usbs->type == MMC_SD)
		{
			lv_label_set_text_static(lbl_tip,
				"Note: To end it, #C7EA46 safely eject# from inside the OS.\n"
				"#FFDD00 DO NOT remove the cable!#");
		}
		else
		{
			lv_label_set_text_static(lbl_tip,
				"Note: To end it, #C7EA46 safely eject# from inside the OS.\n"
				"#FFDD00 If it's not mounted, you might need to remove the cable!#");
		}
	}
	else
	{
		lv_label_set_text_static(lbl_tip,
			"Note: To end it, #C7EA46 safely eject# from inside the OS\n"
			"or by removing the cable!#");
	}
	lv_obj_set_style_text_align(lbl_tip, LV_TEXT_ALIGN_CENTER, 0);

	nyx_mbox_add_btns(mbox, mbox_btn_map_dis, NULL);
	manual_system_maintenance(true);

	// Dim backlight.
	display_backlight_brightness(20, 1000);

	nyx_usb_ctrl_stop();
	usb_device_gadget_ums(usbs);

	// Restore backlight.
	display_backlight_brightness(h_cfg.backlight - 20, 1000);

	nyx_mbox_add_btns(mbox, mbox_btn_map, NULL);

	ums_mbox = mbox;

	switch (usbs->action)
	{
	case UMS_ACTION_REBOOT:
		nyx_reboot(false);
		break;
	case UMS_ACTION_RELOAD:
		reload_nyx(NULL, true);
		break;
	case UMS_ACTION_REBOOT_OFW:
		nyx_reboot(true);
		break;
	case UMS_ACTION_REBOOT_RCM:
		power_set_state(REBOOT_RCM);
		break;
	case UMS_ACTION_POWER_OFF:
		power_set_state(POWER_OFF_RESET);
		break;
	case UMS_ACTION_LAUNCH:
		nyx_launch_hos(usbs->action_arg, 0);
		break;
	case UMS_ACTION_LAUNCH_MORE_CFG:
		nyx_launch_hos(usbs->action_arg, 1);
		break;
	case UMS_ACTION_UMS:
		usb_msc_emmc_read_only = usbs->action_arg & HEKATE_USB_UMS_RO;
		_run_ums_type(usbs->action_arg & ~HEKATE_USB_UMS_RO);
		return LV_RESULT_OK;
	}

	nyx_usb_ctrl_start();

	return LV_RESULT_OK;
}

static lv_result_t _create_mbox_ums_error(int error)
{
	static const char *mbox_btn_map[] = { "\251", "\222OK", "\251", "" };

	switch (error)
	{
	case 1:
		nyx_mbox_create("#FF8000 USB Mass Storage#\n\n#FFFF00 Error mounting SD Card!#", mbox_btn_map, NULL, LV_HOR_RES / 9 * 5);
		break;
	case 2:
		nyx_mbox_create("#FF8000 USB Mass Storage#\n\n#FFFF00 No emuMMC found active!#", mbox_btn_map, NULL, LV_HOR_RES / 9 * 5);
		break;
	case 3:
		nyx_mbox_create("#FF8000 USB Mass Storage#\n\n#FFFF00 Active emuMMC is not partition based!#", mbox_btn_map, NULL, LV_HOR_RES / 9 * 5);
		break;
	}

	return LV_RESULT_OK;
}

static void usb_gadget_set_text(void *lbl, const char *text)
{
	lv_label_set_text(lbl, text);
	manual_system_maintenance(true);
}

static lv_result_t _action_hid_jc(lv_obj_t *btn)
{
	// Reduce BPMP, RAM and backlight and power off SDMMC1 to conserve power.
	sd_end();
	minerva_change_freq(FREQ_800);
	bpmp_clk_rate_relaxed(true);
	display_backlight_brightness(10, 1000);

	usb_ctxt_t usbs;
	usbs.type = USB_HID_GAMEPAD;
	usbs.system_maintenance = &manual_system_maintenance;
	usbs.set_text = &usb_gadget_set_text;

	_create_mbox_hid(&usbs);

	// Restore BPMP, RAM and backlight.
	minerva_change_freq(FREQ_1600);
	bpmp_clk_rate_relaxed(false);
	display_backlight_brightness(h_cfg.backlight - 20, 1000);

	return LV_RESULT_OK;
}

lv_result_t action_ums_sd(lv_obj_t *btn)
{
	usb_ctxt_t usbs;
	usbs.type = MMC_SD;
	usbs.partition = 0;
	usbs.offset = 0;
	usbs.sectors = 0;
	usbs.ro = 0;
	usbs.system_maintenance = &manual_system_maintenance;
	usbs.set_text = &usb_gadget_set_text;

	_create_mbox_ums(&usbs);

	return LV_RESULT_OK;
}

static lv_result_t _action_ums_emmc_boot0(lv_obj_t *btn)
{
	if (!nyx_emmc_check_battery_enough())
		return LV_RESULT_OK;

	usb_ctxt_t usbs;
	usbs.type = MMC_EMMC;
	usbs.partition = EMMC_BOOT0 + 1;
	usbs.offset = 0;
	usbs.sectors = 0;
	usbs.ro = usb_msc_emmc_read_only;
	usbs.system_maintenance = &manual_system_maintenance;
	usbs.set_text = &usb_gadget_set_text;

	_create_mbox_ums(&usbs);

	return LV_RESULT_OK;
}

static lv_result_t _action_ums_emmc_boot1(lv_obj_t *btn)
{
	if (!nyx_emmc_check_battery_enough())
		return LV_RESULT_OK;

	usb_ctxt_t usbs;
	usbs.type = MMC_EMMC;
	usbs.partition = EMMC_BOOT1 + 1;
	usbs.offset = 0;
	usbs.sectors = 0;
	usbs.ro = usb_msc_emmc_read_only;
	usbs.system_maintenance = &manual_system_maintenance;
	usbs.set_text = &usb_gadget_set_text;

	_create_mbox_ums(&usbs);

	return LV_RESULT_OK;
}

static lv_result_t _action_ums_emmc_gpp(lv_obj_t *btn)
{
	if (!nyx_emmc_check_battery_enough())
		return LV_RESULT_OK;

	usb_ctxt_t usbs;
	usbs.type = MMC_EMMC;
	usbs.partition = EMMC_GPP + 1;
	usbs.offset = 0;
	usbs.sectors = 0;
	usbs.ro = usb_msc_emmc_read_only;
	usbs.system_maintenance = &manual_system_maintenance;
	usbs.set_text = &usb_gadget_set_text;

	_create_mbox_ums(&usbs);

	return LV_RESULT_OK;
}

static lv_result_t _action_ums_emuemmc_boot0(lv_obj_t *btn)
{
	if (!nyx_emmc_check_battery_enough())
		return LV_RESULT_OK;

	usb_ctxt_t usbs;

	int error = sd_mount();
	if (!error)
	{
		emummc_cfg_t emu_info;
		load_emummc_cfg(&emu_info);

		error = 2;
		if (emu_info.enabled)
		{
			error = 3;
			if (emu_info.sector)
			{
				error = 0;
				usbs.offset = emu_info.sector;
			}
		}

		if (emu_info.path)
			free(emu_info.path);
		if (emu_info.nintendo_path)
			free(emu_info.nintendo_path);
	}
	sd_unmount();

	if (error)
		_create_mbox_ums_error(error);
	else
	{
		usbs.type = MMC_SD;
		usbs.partition = EMMC_BOOT0 + 1;
		usbs.sectors = 0x2000; // Forced 4MB.
		usbs.ro = usb_msc_emmc_read_only;
		usbs.system_maintenance = &manual_system_maintenance;
		usbs.set_text = &usb_gadget_set_text;
		_create_mbox_ums(&usbs);
	}

	return LV_RESULT_OK;
}

static lv_result_t _action_ums_emuemmc_boot1(lv_obj_t *btn)
{
	if (!nyx_emmc_check_battery_enough())
		return LV_RESULT_OK;

	usb_ctxt_t usbs;

	int error = sd_mount();
	if (!error)
	{
		emummc_cfg_t emu_info;
		load_emummc_cfg(&emu_info);

		error = 2;
		if (emu_info.enabled)
		{
			error = 3;
			if (emu_info.sector)
			{
				error = 0;
				usbs.offset = emu_info.sector + 0x2000;
			}
		}

		if (emu_info.path)
			free(emu_info.path);
		if (emu_info.nintendo_path)
			free(emu_info.nintendo_path);
	}
	sd_unmount();

	if (error)
		_create_mbox_ums_error(error);
	else
	{
		usbs.type = MMC_SD;
		usbs.partition = EMMC_BOOT1 + 1;
		usbs.sectors = 0x2000; // Forced 4MB.
		usbs.ro = usb_msc_emmc_read_only;
		usbs.system_maintenance = &manual_system_maintenance;
		usbs.set_text = &usb_gadget_set_text;
		_create_mbox_ums(&usbs);
	}

	return LV_RESULT_OK;
}

static lv_result_t _action_ums_emuemmc_gpp(lv_obj_t *btn)
{
	if (!nyx_emmc_check_battery_enough())
		return LV_RESULT_OK;

	usb_ctxt_t usbs;

	int error = sd_mount();
	if (!error)
	{
		emummc_cfg_t emu_info;
		load_emummc_cfg(&emu_info);

		error = 2;
		if (emu_info.enabled)
		{
			error = 3;
			if (emu_info.sector)
			{
				error = 1;
				usbs.offset = emu_info.sector + 0x4000;

				u8 *gpt = malloc(SD_BLOCKSIZE);
				if (!sdmmc_storage_read(&sd_storage, usbs.offset + 1, 1, gpt))
				{
					if (!memcmp(gpt, "EFI PART", 8))
					{
						error = 0;
						usbs.sectors = *(u32 *)(gpt + 0x20) + 1; // Backup LBA + 1.
					}
				}
			}
		}

		if (emu_info.path)
			free(emu_info.path);
		if (emu_info.nintendo_path)
			free(emu_info.nintendo_path);
	}
	sd_unmount();

	if (error)
		_create_mbox_ums_error(error);
	else
	{
		usbs.type = MMC_SD;
		usbs.partition = EMMC_GPP + 1;
		usbs.ro = usb_msc_emmc_read_only;
		usbs.system_maintenance = &manual_system_maintenance;
		usbs.set_text = &usb_gadget_set_text;
		_create_mbox_ums(&usbs);
	}

	return LV_RESULT_OK;
}

static void _run_ums_type(u8 type)
{
	switch (type)
	{
	case NYX_UMS_SD_CARD:
		action_ums_sd(NULL);
		break;
	case NYX_UMS_EMMC_BOOT0:
		_action_ums_emmc_boot0(NULL);
		break;
	case NYX_UMS_EMMC_BOOT1:
		_action_ums_emmc_boot1(NULL);
		break;
	case NYX_UMS_EMMC_GPP:
		_action_ums_emmc_gpp(NULL);
		break;
	case NYX_UMS_EMUMMC_BOOT0:
		_action_ums_emuemmc_boot0(NULL);
		break;
	case NYX_UMS_EMUMMC_BOOT1:
		_action_ums_emuemmc_boot1(NULL);
		break;
	case NYX_UMS_EMUMMC_GPP:
		_action_ums_emuemmc_gpp(NULL);
		break;
	}
}

void nyx_run_ums(void *param)
{
	u32 *cfg = param;

	u8 type = (*cfg) >> 24;
	*cfg = *cfg & (~NYX_CFG_EXTRA);

	// Disable read only flag.
	usb_msc_emmc_read_only = false;

	_run_ums_type(type);
}

static usb_ctxt_t usb_ctrl_ctxt;
static lv_timer_t *usb_ctrl_task;

static void _usb_ctrl_set_text(void *lbl, const char *text)
{
	nyx_status_bar_usb(text[0] ? 2 : 1);
}

static void _ctrl_action(u32 action, u32 arg)
{
	switch (action)
	{
	case UMS_ACTION_REBOOT:
		nyx_usb_ctrl_stop();
		nyx_reboot(false);
		break;
	case UMS_ACTION_RELOAD:
		nyx_usb_ctrl_stop();
		reload_nyx(NULL, true);
		break;
	case UMS_ACTION_REBOOT_OFW:
		nyx_usb_ctrl_stop();
		nyx_reboot(true);
		break;
	case UMS_ACTION_REBOOT_RCM:
		nyx_usb_ctrl_stop();
		power_set_state(REBOOT_RCM);
		break;
	case UMS_ACTION_POWER_OFF:
		nyx_usb_ctrl_stop();
		power_set_state(POWER_OFF_RESET);
		break;
	case UMS_ACTION_LAUNCH:
		nyx_launch_hos(arg, 0);
		break;
	case UMS_ACTION_LAUNCH_MORE_CFG:
		nyx_launch_hos(arg, 1);
		break;
	case UMS_ACTION_UMS:
		usb_msc_emmc_read_only = arg & HEKATE_USB_UMS_RO;
		_run_ums_type(arg & ~HEKATE_USB_UMS_RO);
		break;
	}
}

// Sets the clock offset from the host's local time and saves it
static void _ctrl_apply_time(u32 epoch)
{
	rtc_time_t time;
	max77620_rtc_get_time(&time);
	n_cfg.timeoffset = epoch - max77620_rtc_date_to_epoch(&time);

	max77620_rtc_epoch_to_date(epoch, &time);
	u16 md = (time.month << 8) | time.day;
	if (n_cfg.timedst && md >= 0x31C && md < 0xA1C)
		n_cfg.timeoffset -= 3600;
	if (!n_cfg.timeoffset)
		n_cfg.timeoffset = 1;

	max77620_rtc_set_epoch_offset((int)n_cfg.timeoffset);
	create_nyx_config_entry(false);
}

static void _usb_ctrl_poll(void *param)
{
	u32 epoch;
	if (usb_hekate_take_time(&epoch))
		_ctrl_apply_time(epoch);

	if (usb_device_gadget_ctrl_poll(&usb_ctrl_ctxt))
	{
		u32 action = usb_ctrl_ctxt.action;
		usb_ctrl_ctxt.action = UMS_ACTION_NONE;
		_ctrl_action(action, usb_ctrl_ctxt.action_arg);
		return;
	}

	if (usb_device_gadget_ctrl_uart_poll(&usb_ctrl_ctxt))
	{
		u32 action = usb_ctrl_ctxt.action;
		usb_ctrl_ctxt.action = UMS_ACTION_NONE;
		_ctrl_action(action, usb_ctrl_ctxt.action_arg);
	}
}

static void _uart_ctrl_start()
{
	if (!n_cfg.uart_ctrl)
		return;

	gpio_config(GPIO_PORT_G, GPIO_PIN_0, GPIO_MODE_SPIO);
	pinmux_config_uart(UART_B);
	clock_enable_uart(UART_B);
	uart_init(UART_B, 115200, UART_AO_TX_AO_RX);
	usb_device_gadget_ctrl_uart_start(UART_B);
}

void nyx_usb_ctrl_start()
{
	bool usb = n_cfg.usb_ctrl && usb_device_gadget_ctrl_supported();

	usb_device_gadget_ctrl_set_debug(0x100 | (n_cfg.uart_ctrl << 4) | n_cfg.usb_ctrl);

	if (!usb && !n_cfg.uart_ctrl)
		return;

	if (!sd_mount())
	{
		usb_hekate_scan_boot_entries();
		sd_unmount();
	}
	else
		usb_hekate_clear_boot_entries();

	usb_ctrl_ctxt.label    = NULL;
	usb_ctrl_ctxt.set_text = _usb_ctrl_set_text;

	_uart_ctrl_start();

	if (usb && usb_device_gadget_ctrl_start(&usb_ctrl_ctxt))
		usb = false;

	if (!usb && !n_cfg.uart_ctrl)
		return;

	if (!usb_ctrl_task)
		usb_ctrl_task = nyx_task_create(_usb_ctrl_poll, 1, NULL);
}

void nyx_usb_ctrl_stop()
{
	if (usb_ctrl_task)
	{
		nyx_task_del(usb_ctrl_task);
		usb_ctrl_task = NULL;
	}

	usb_device_gadget_ctrl_end();
	usb_device_gadget_ctrl_uart_end();
	nyx_status_bar_usb(0);
}

static lv_result_t _emmc_read_only_toggle(lv_obj_t *btn)
{
	nyx_generic_onoff_toggle(btn);

	usb_msc_emmc_read_only = lv_obj_is_checked(btn);

	return LV_RESULT_OK;
}

static lv_obj_t *_create_btn_row(lv_obj_t *parent)
{
	lv_obj_t *row = nyx_cont_create(parent);
	lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_style_pad_column(row, LV_DPI / 10, 0);

	return row;
}

static lv_result_t _create_window_usb_tools(lv_obj_t *parent)
{
	lv_obj_t *win = nyx_create_standard_window(SYMBOL_USB" USB Tools", NULL);
	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(win, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
	lv_obj_set_style_pad_top(win, LV_DPI / 4, 0);

	// Create USB Mass Storage container.
	lv_obj_t *h1 = nyx_section_create(win, "USB Mass Storage", (LV_HOR_RES / 9) * 5);

	// Create SD UMS button.
	nyx_btn_create(h1, SYMBOL_SD"  SD Card", action_ums_sd);

	nyx_hint_create(h1,
		"Allows you to mount the SD Card to a PC/Phone.\n"
		"#C7EA46 All operating systems are supported. Access is# #FF8000 Read/Write.#");

	lv_obj_t *row = _create_btn_row(h1);
	lv_obj_set_style_margin_top(row, LV_DPI / 5, 0);
	nyx_btn_create(row, SYMBOL_CHIP"  eMMC RAW GPP", _action_ums_emmc_gpp);
	nyx_btn_create(row, "BOOT0", _action_ums_emmc_boot0);
	nyx_btn_create(row, "BOOT1", _action_ums_emmc_boot1);

	row = _create_btn_row(h1);
	nyx_btn_create(row, SYMBOL_MODULES_ALT"  emu RAW GPP", _action_ums_emuemmc_gpp);
	nyx_btn_create(row, "BOOT0", _action_ums_emuemmc_boot0);
	nyx_btn_create(row, "BOOT1", _action_ums_emuemmc_boot1);

	row = _create_btn_row(h1);
	lv_obj_set_width(row, LV_PCT(100));
	nyx_hint_create(row,
		"Allows you to mount the eMMC/emuMMC.\n"
		"#C7EA46 Default access is# #FF8000 read-only.#");

	lv_obj_t *h_write = nyx_cont_create(row);
	lv_obj_set_width(h_write, (LV_HOR_RES / 9) * 2);

	// Create read/write access button.
	lv_obj_t *btn_write_access = lv_button_create(h_write);
	nyx_create_onoff_button(h_write, btn_write_access, SYMBOL_EDIT" Read-Only", _emmc_read_only_toggle, false);
	if (!n_cfg.ums_emmc_rw)
		lv_obj_set_checked(btn_write_access, true);
	_emmc_read_only_toggle(btn_write_access);

	// Create USB Input Devices container.
	lv_obj_t *h2 = nyx_section_create(win, "USB Input Devices", (LV_HOR_RES / 9) * 3);

	// Create Gamepad button.
	nyx_btn_create(h2, SYMBOL_CIRCUIT"  Gamepad", _action_hid_jc);

	nyx_hint_create(h2,
		"Plug-in the Joy-Con and convert the device\n"
		"into a gamepad for PC or Phone.\n"
		"#C7EA46 Needs both Joy-Con in order to function.#");

	return LV_RESULT_OK;
}

static int _fix_attributes(lv_obj_t *lb_val, char *path, u32 *total)
{
	FRESULT res;
	DIR dir;
	u32 dirLength = 0;
	static FILINFO fno;

	// Open directory.
	res = f_opendir(&dir, path);
	if (res != FR_OK)
		return res;

	dirLength = strlen(path);

	// Hard limit path to 1024 characters. Do not result to error.
	if (dirLength > 1024)
	{
		total[2]++;
		goto out;
	}

	for (;;)
	{
		// Clear file or folder path.
		path[dirLength] = 0;

		// Read a directory item.
		res = f_readdir(&dir, &fno);

		// Break on error or end of dir.
		if (res != FR_OK || fno.fname[0] == 0)
			break;

		// Set new directory or file.
		memcpy(&path[dirLength], "/", 1);
		strcpy(&path[dirLength + 1], fno.fname);

		// Is it a directory?
		if (fno.fattrib & AM_DIR)
		{
			// Check if it's a HOS single file folder.
			strcat(path, "/00");
			bool is_hos_special = !f_stat(path, NULL);
			path[strlen(path) - 3] = 0;

			// Set archive bit to HOS single file folders.
			if (is_hos_special)
			{
				if (!(fno.fattrib & AM_ARC))
				{
					if (!f_chmod(path, AM_ARC, AM_ARC))
						total[0]++;
					else
						total[3]++;
				}
			}
			else if (fno.fattrib & AM_ARC) // If not, clear the archive bit.
			{
				if (!f_chmod(path, 0, AM_ARC))
					total[1]++;
				else
					total[3]++;
			}

			lv_label_set_text(lb_val, path);
			manual_system_maintenance(true);

			// Enter the directory.
			res = _fix_attributes(lb_val, path, total);
			if (res != FR_OK)
				break;
		}
	}

out:
	f_closedir(&dir);

	return res;
}

static lv_obj_t *_create_text_label(lv_obj_t *parent)
{
	lv_obj_t *label = nyx_label_create(parent, NULL);
	lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
	lv_obj_set_width(label, LV_PCT(100));

	return label;
}

static lv_result_t _create_window_unset_abit_tool(lv_obj_t *btn)
{
	lv_obj_t *win = nyx_create_standard_window(SYMBOL_COPY" Fix Archive Bit (All folders)", NULL);
	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_style_pad_row(win, LV_DPI / 4, 0);

	// Disable buttons.
	nyx_window_toggle_buttons(win, true);

	lv_obj_t *lb_desc = _create_text_label(win);

	if (sd_mount())
		lv_label_set_text(lb_desc, "#FFDD00 Failed to init SD!#");
	else
	{
		lv_label_set_text(lb_desc, "#00DDFF Traversing all SD card files!#\nThis may take some time...");

		lv_obj_t *lb_val = _create_text_label(win);
		lv_label_set_text(lb_val, "");

		char *path = malloc(0x1000);
		path[0] = 0;

		u32 total[4] = { 0 };
		_fix_attributes(lb_val, path, total);

		sd_unmount();

		lv_obj_t *lb_desc2 = _create_text_label(win);

		char *txt_buf = malloc(0x500);

		if (!total[0] && !total[1])
			s_printf(txt_buf, "#96FF00 Done! No change was needed.#");
		else
			s_printf(txt_buf, "#96FF00 Done! Archive bits fixed:# #FF8000 %d unset and %d set!#", total[1], total[0]);

		// Check errors.
		if (total[2] || total[3])
		{
			s_printf(txt_buf, "\n\n#FFDD00 Errors: folder accesses: %d, arc bit fixes: %d!#\n"
					          "#FFDD00 Filesystem should be checked for errors.#",
					          total[2], total[3]);
		}

		lv_label_set_text(lb_desc2, txt_buf);

		free(txt_buf);
		free(path);
	}

	// Enable buttons.
	nyx_window_toggle_buttons(win, false);

	return LV_RESULT_OK;
}

static lv_result_t _create_mbox_fix_touchscreen(lv_obj_t *btn)
{
	int res = 1;

	static const char *mbox_btn_map[] = { "\251", "\222OK", "\251", "" };

	char *txt_buf = malloc(SZ_16K);
	strcpy(txt_buf, "#FF8000 Don't touch the screen!#\n\nThe tuning process will start in ");
	u32 text_idx = strlen(txt_buf);

	lv_obj_t *mbox = nyx_mbox_create(
		"#FFDD00 Warning: Only run this if you really have issues!#\n\n"
		"Press #FF8000 POWER# to Continue.\nPress #FF8000 VOL# to abort.",
		NULL, NULL, LV_HOR_RES / 9 * 6);
	manual_system_maintenance(true);

	if (!(btn_wait() & BTN_POWER))
		goto out;

	manual_system_maintenance(true);
	nyx_mbox_set_text(mbox, txt_buf);

	u32 seconds = 5;
	while (seconds)
	{
		s_printf(txt_buf + text_idx, "%d seconds...", seconds);
		nyx_mbox_set_text(mbox, txt_buf);
		manual_system_maintenance(true);
		msleep(1000);
		seconds--;
	}

	u8 err[2];
	if (touch_panel_ito_test(err))
		goto ito_failed;

	if (!err[0] && !err[1])
	{
		res = touch_execute_autotune();
		if (!res)
			goto out;
	}
	else
	{
		touch_sense_enable();

		s_printf(txt_buf, "#FFFF00 ITO Test: ");
		switch (err[0])
		{
		case ITO_FORCE_OPEN:
			strcat(txt_buf, "Force Open");
			break;
		case ITO_SENSE_OPEN:
			strcat(txt_buf, "Sense Open");
			break;
		case ITO_FORCE_SHRT_GND:
			strcat(txt_buf, "Force Short to GND");
			break;
		case ITO_SENSE_SHRT_GND:
			strcat(txt_buf, "Sense Short to GND");
			break;
		case ITO_FORCE_SHRT_VCM:
			strcat(txt_buf, "Force Short to VDD");
			break;
		case ITO_SENSE_SHRT_VCM:
			strcat(txt_buf, "Sense Short to VDD");
			break;
		case ITO_FORCE_SHRT_FORCE:
			strcat(txt_buf, "Force Short to Force");
			break;
		case ITO_SENSE_SHRT_SENSE:
			strcat(txt_buf, "Sense Short to Sense");
			break;
		case ITO_F2E_SENSE:
			strcat(txt_buf, "Force Short to Sense");
			break;
		case ITO_FPC_FORCE_OPEN:
			strcat(txt_buf, "FPC Force Open");
			break;
		case ITO_FPC_SENSE_OPEN:
			strcat(txt_buf, "FPC Sense Open");
			break;
		default:
			strcat(txt_buf, "Unknown");
			break;

		}
		s_printf(txt_buf + strlen(txt_buf), " (%d), Chn: %d#\n\n", err[0], err[1]);
		strcat(txt_buf, "#FFFF00 The touchscreen calibration failed!");
		nyx_mbox_set_text(mbox, txt_buf);
		goto out2;
	}

ito_failed:
	touch_sense_enable();

out:
	if (!res)
		nyx_mbox_set_text(mbox, "#C7EA46 The touchscreen calibration finished!");
	else
		nyx_mbox_set_text(mbox, "#FFFF00 The touchscreen calibration failed!");

out2:
	nyx_mbox_add_btns(mbox, mbox_btn_map, NULL);

	free(txt_buf);

	return LV_RESULT_OK;
}

static lv_result_t _create_window_dump_pk12_tool(lv_obj_t *btn)
{
	lv_obj_t *win = nyx_create_standard_window(SYMBOL_MODULES" Dump package1/2", NULL);
	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_ROW);

	// Disable buttons.
	nyx_window_toggle_buttons(win, true);

	lv_obj_t *lb_desc = nyx_label_create(win, NULL);
	lv_obj_add_style(lb_desc, &nyx_st.mono, 0);
	lv_label_set_long_mode(lb_desc, LV_LABEL_LONG_MODE_WRAP);
	lv_obj_set_width(lb_desc, LV_PCT(50));

	lv_obj_t *lb_desc2 = nyx_label_create(win, " ");
	lv_obj_add_style(lb_desc2, &nyx_st.mono, 0);
	lv_label_set_long_mode(lb_desc2, LV_LABEL_LONG_MODE_WRAP);
	lv_obj_set_width(lb_desc2, LV_PCT(50));

	if (sd_mount())
	{
		lv_label_set_text(lb_desc, "#FFDD00 Failed to init SD!#");

		goto out_end;
	}

	char path[128];

	u8 mkey = 0;
	u8 *pkg1 = zalloc(SZ_256K);
	u8 *warmboot = zalloc(SZ_256K);
	u8 *secmon = zalloc(SZ_256K);
	u8 *loader = zalloc(SZ_256K);
	u8 *pkg2   = zalloc(SZ_8M);

	char *txt_buf  = malloc(SZ_16K);

	if (emmc_initialize(false))
	{
		lv_label_set_text(lb_desc, "#FFDD00 Failed to init eMMC!#");

		goto out_free;
	}

	char *bct_paths[2] = {
		"/pkg/main",
		"/pkg/safe"
	};

	char *pkg1_paths[2] = {
		"/pkg/main/pkg1",
		"/pkg/safe/pkg1"
	};

	char *pkg2_partitions[2] = {
		"BCPKG2-1-Normal-Main",
		"BCPKG2-3-SafeMode-Main"
	};

	char *pkg2_paths[2] = {
		"/pkg/main/pkg2",
		"/pkg/safe/pkg2"
	};

	char *pkg2ini_paths[2] = {
		"/pkg/main/pkg2/ini",
		"/pkg/safe/pkg2/ini"
	};

	// Create main directories.
	emmcsn_path_impl(path, "/pkg", "", &emmc_storage);
	emmcsn_path_impl(path, "/pkg/main", "", &emmc_storage);
	emmcsn_path_impl(path, "/pkg/safe", "", &emmc_storage);

	// Parse eMMC GPT.
	emmc_set_partition(EMMC_GPP);
	LIST_INIT(gpt);
	emmc_gpt_parse(&gpt);

	lv_obj_t *lb_log = lb_desc;
	for (u32 idx = 0; idx < 2; idx++)
	{
		if (idx)
			lb_log = lb_desc2;

		// Read package1.
		char *build_date = malloc(32);
		u32   pk1_offset = h_cfg.t210b01 ? sizeof(bl_hdr_t210b01_t) : 0; // Skip T210B01 OEM header.
		emmc_set_partition(!idx ? EMMC_BOOT0 : EMMC_BOOT1);
		sdmmc_storage_read(&emmc_storage,
			!idx ? PKG1_BOOTLOADER_MAIN_OFFSET : PKG1_BOOTLOADER_SAFE_OFFSET, PKG1_BOOTLOADER_SIZE / EMMC_BLOCKSIZE, pkg1);

		const pkg1_id_t *pkg1_id = pkg1_identify(pkg1 + pk1_offset, build_date);

		s_printf(txt_buf, "#00DDFF Found %s pkg1 ('%s')#\n\n", !idx ? "Main" : "Safe", build_date);
		lv_label_set_text(lb_log, txt_buf);
		manual_system_maintenance(true);
		free(build_date);

		// Dump package1 in its encrypted state.
		emmcsn_path_impl(path, pkg1_paths[idx], "pkg1_enc.bin", &emmc_storage);
		bool res = sd_save_to_file(pkg1, PKG1_BOOTLOADER_SIZE, path);

		// Exit if unknown.
		if (!pkg1_id)
		{
			strcat(txt_buf, "#FFDD00 Unknown pkg1 version!#");
			lv_label_set_text(lb_log, txt_buf);
			manual_system_maintenance(true);

			if (!res)
			{
				strcat(txt_buf, "\nEncrypted pkg1 extracted to pkg1_enc.bin");
				lv_label_set_text(lb_log, txt_buf);
				manual_system_maintenance(true);
			}

			goto out;
		}

		mkey = pkg1_id->mkey;

		tsec_ctxt_t tsec_ctxt = {0};
		tsec_ctxt.fw = (void *)(pkg1 + pkg1_id->tsec_off);
		tsec_ctxt.pkg1 = (void *)pkg1;
		tsec_ctxt.pkg11_off = pkg1_id->pkg11_off;

		// Read the correct eks for older HOS versions.
		const u32 eks_size = sizeof(pkg1_eks_t);
		pkg1_eks_t *eks = malloc(eks_size);
		emmc_set_partition(EMMC_BOOT0);
		sdmmc_storage_read(&emmc_storage, PKG1_HOS_EKS_OFFSET + (mkey * eks_size) / EMMC_BLOCKSIZE,
										  eks_size / EMMC_BLOCKSIZE, eks);

		// Generate keys.
		hos_keygen(eks, mkey, &tsec_ctxt);
		free(eks);

		// Decrypt.
		if (h_cfg.t210b01 || mkey <= HOS_MKEY_VER_600)
		{
			if (!pkg1_decrypt(pkg1_id, pkg1))
			{
				strcat(txt_buf, "#FFDD00 Pkg1 decryption failed!#\n");
				if (h_cfg.t210b01)
					strcat(txt_buf, "#FFDD00 Is BEK missing?#\n");
				lv_label_set_text(lb_log, txt_buf);
				goto out;
			}
		}

		// Dump the BCTs from blocks 2/3 (backup) which are normally valid.
		static const u32 BCT_SIZE = 0x2800;
		static const u32 BLK_SIZE = SZ_16K / EMMC_BLOCKSIZE;
		u8 *bct = zalloc(BCT_SIZE);
		sdmmc_storage_read(&emmc_storage, BLK_SIZE * 2 + BLK_SIZE * idx, BCT_SIZE / EMMC_BLOCKSIZE, bct);
		emmcsn_path_impl(path, bct_paths[idx], "bct.bin", &emmc_storage);
		if (sd_save_to_file(bct, 0x2800, path))
			goto out;
		if (h_cfg.t210b01)
		{
			se_aes_iv_clear(13);
			se_aes_crypt_cbc(13, DECRYPT, bct + 0x480, bct + 0x480, BCT_SIZE - 0x480);
			emmcsn_path_impl(path, bct_paths[idx], "bct_decr.bin", &emmc_storage);
			if (sd_save_to_file(bct, 0x2800, path))
				goto out;
		}

		// Dump package1.1 contents.
		if (h_cfg.t210b01 || mkey <= HOS_MKEY_VER_620)
		{
			pkg1_unpack(warmboot, secmon, loader, pkg1_id, pkg1 + pk1_offset);
			pk11_hdr_t *hdr_pk11 = (pk11_hdr_t *)(pkg1 + pk1_offset + pkg1_id->pkg11_off + 0x20);

			// Display info.
			s_printf(txt_buf + strlen(txt_buf),
				"#C7EA46 NX Bootloader size:  #0x%05X\n"
				"#C7EA46 Secure monitor size: #0x%05X\n"
				"#C7EA46 Warmboot size:       #0x%05X\n\n",
				hdr_pk11->ldr_size, hdr_pk11->sm_size, hdr_pk11->wb_size);

			lv_label_set_text(lb_log, txt_buf);
			manual_system_maintenance(true);

			// Dump package1.1.
			emmcsn_path_impl(path, pkg1_paths[idx], "pkg1_decr.bin", &emmc_storage);
			if (sd_save_to_file(pkg1, SZ_256K, path))
				goto out;
			strcat(txt_buf, "Package1 extracted to pkg1_decr.bin\n");
			lv_label_set_text(lb_log, txt_buf);
			manual_system_maintenance(true);

			// Dump nxbootloader.
			emmcsn_path_impl(path, pkg1_paths[idx], "nxloader.bin", &emmc_storage);
			if (sd_save_to_file(loader, hdr_pk11->ldr_size, path))
				goto out;
			strcat(txt_buf, "NX Bootloader extracted to nxloader.bin\n");
			lv_label_set_text(lb_log, txt_buf);
			manual_system_maintenance(true);

			// Dump secmon.
			emmcsn_path_impl(path, pkg1_paths[idx], "secmon.bin", &emmc_storage);
			if (sd_save_to_file(secmon, hdr_pk11->sm_size, path))
				goto out;
			strcat(txt_buf, "Secure Monitor extracted to secmon.bin\n");
			lv_label_set_text(lb_log, txt_buf);
			manual_system_maintenance(true);

			// Dump warmboot.
			emmcsn_path_impl(path, pkg1_paths[idx], "warmboot.bin", &emmc_storage);
			if (sd_save_to_file(warmboot, hdr_pk11->wb_size, path))
				goto out;
			// If T210B01, save a copy of decrypted warmboot binary also.
			if (h_cfg.t210b01)
			{

				se_aes_iv_clear(13);
				se_aes_crypt_cbc(13, DECRYPT, warmboot + 0x330, warmboot + 0x330, hdr_pk11->wb_size - 0x330);
				emmcsn_path_impl(path, pkg1_paths[idx], "warmboot_dec.bin", &emmc_storage);
				if (sd_save_to_file(warmboot, hdr_pk11->wb_size, path))
					goto out;
			}
			strcat(txt_buf, "Warmboot extracted to warmboot.bin\n\n");
			lv_label_set_text(lb_log, txt_buf);
			manual_system_maintenance(true);
		}

		// Find and dump package2 partition.
		emmc_set_partition(EMMC_GPP);
		emmc_part_t *pkg2_part = emmc_part_find(&gpt, pkg2_partitions[idx]);
		if (!pkg2_part)
			goto out;

		// Read in package2 header and get package2 real size.
		static const u32 PKG2_OFFSET = 0x4000;
		u8 *tmp = malloc(EMMC_BLOCKSIZE);
		emmc_part_read(pkg2_part, PKG2_OFFSET / EMMC_BLOCKSIZE, 1, tmp);
		u32 *hdr_pkg2_raw = (u32 *)(tmp + 0x100);
		u32 pkg2_size = hdr_pkg2_raw[0] ^ hdr_pkg2_raw[2] ^ hdr_pkg2_raw[3];
		free(tmp);

		// Read in package2.
		u32 pkg2_size_aligned = ALIGN(pkg2_size, EMMC_BLOCKSIZE);
		emmc_part_read(pkg2_part, PKG2_OFFSET / EMMC_BLOCKSIZE, pkg2_size_aligned / EMMC_BLOCKSIZE, pkg2);

		// Dump encrypted package2.
		emmcsn_path_impl(path, pkg2_paths[idx], "pkg2_encr.bin", &emmc_storage);
		res = sd_save_to_file(pkg2, pkg2_size, path);

		// Decrypt package2 and parse KIP1 blobs in INI1 section.
		pkg2_hdr_t *pkg2_hdr = pkg2_decrypt(pkg2, mkey);
		if (!pkg2_hdr)
		{
			strcat(txt_buf, "#FFDD00 Pkg2 decryption failed!#");
			lv_label_set_text(lb_log, txt_buf);
			manual_system_maintenance(true);

			if (!res)
			{
				strcat(txt_buf, "\npkg2 encrypted extracted to pkg2_encr.bin\n");
				lv_label_set_text(lb_log, txt_buf);
				manual_system_maintenance(true);
			}

			// Clear EKS slot, in case something went wrong with tsec keygen.
			hos_eks_clear(mkey);

			goto out;
		}

		// Display info.
		s_printf(txt_buf + strlen(txt_buf),
			"#C7EA46 Kernel size:   #0x%06X\n"
			"#C7EA46 INI1 size:     #0x%06X\n\n",
			pkg2_hdr->sec_size[PKG2_SEC_KERNEL], pkg2_hdr->sec_size[PKG2_SEC_INI1]);

		lv_label_set_text(lb_log, txt_buf);
		manual_system_maintenance(true);

		// Dump pkg2.1.
		emmcsn_path_impl(path, pkg2_paths[idx], "pkg2_decr.bin", &emmc_storage);
		if (sd_save_to_file(pkg2, pkg2_hdr->sec_size[PKG2_SEC_KERNEL] + pkg2_hdr->sec_size[PKG2_SEC_INI1], path))
			goto out;
		strcat(txt_buf, "Package2 extracted to pkg2_decr.bin\n");
		lv_label_set_text(lb_log, txt_buf);
		manual_system_maintenance(true);

		// Dump kernel.
		emmcsn_path_impl(path, pkg2_paths[idx], "kernel.bin", &emmc_storage);
		if (sd_save_to_file(pkg2_hdr->data, pkg2_hdr->sec_size[PKG2_SEC_KERNEL], path))
			goto out;
		strcat(txt_buf, "Kernel extracted to kernel.bin\n");
		lv_label_set_text(lb_log, txt_buf);
		manual_system_maintenance(true);

		// Dump INI1.
		u32 ini1_off  = pkg2_hdr->sec_size[PKG2_SEC_KERNEL];
		u32 ini1_size = pkg2_hdr->sec_size[PKG2_SEC_INI1];
		if (!ini1_size)
		{
			pkg2_get_newkern_info(pkg2_hdr->data);
			ini1_off  = pkg2_newkern_ini1_start;
			ini1_size = pkg2_newkern_ini1_end - pkg2_newkern_ini1_start;
		}

		if (!ini1_off)
		{
			strcat(txt_buf, "#FFDD00 Failed to dump INI1 and kips!#\n");
			goto out;
		}

		pkg2_ini1_t *ini1 = (pkg2_ini1_t *)(pkg2_hdr->data + ini1_off);
		emmcsn_path_impl(path, pkg2_paths[idx], "ini1.bin", &emmc_storage);
		if (sd_save_to_file(ini1, ini1_size, path))
			goto out;

		strcat(txt_buf, "INI1 extracted to ini1.bin\n");
		lv_label_set_text(lb_log, txt_buf);
		manual_system_maintenance(true);

		char filename[32];
		u8 *ptr = (u8 *)ini1;
		ptr += sizeof(pkg2_ini1_t);

		// Dump all kips.
		for (u32 i = 0; i < ini1->num_procs; i++)
		{
			pkg2_kip1_t *kip1 = (pkg2_kip1_t *)ptr;
			u32 kip1_size = pkg2_calc_kip1_size(kip1);
			char *kip_name = kip1->name;

			// Check if FS supports exFAT.
			if (!strcmp("FS", kip_name))
			{
				u8 *ro_data = malloc(SZ_4M);
				u32 offset      = (kip1->flags & BIT(KIP_TEXT)) ? kip1->sections[KIP_TEXT].size_comp :
																  kip1->sections[KIP_TEXT].size_decomp;
				u32 size_comp   = kip1->sections[KIP_RODATA].size_comp;
				u32 size_decomp = kip1->sections[KIP_RODATA].size_decomp;
				if (kip1->flags & BIT(KIP_RODATA))
					blz_uncompress_srcdest(&kip1->data[offset], size_comp, ro_data, size_decomp);
				else
					memcpy(ro_data, &kip1->data[offset], size_decomp);

				for (u32 i = 0; i < 0x100; i+= sizeof(u32))
				{
					// Check size and name of nss matches.
					if (*(u32 *)&ro_data[i] == 8 && !memcmp("fs.exfat", &ro_data[i + 4], 8))
					{
						kip_name = "FS_exfat";
						break;
					}
				}

				free(ro_data);
			}

			s_printf(filename, "%s.kip1", kip_name);
			emmcsn_path_impl(path, pkg2ini_paths[idx], filename, &emmc_storage);
			if (sd_save_to_file(kip1, kip1_size, path))
				goto out;

			s_printf(txt_buf + strlen(txt_buf), "- Extracted %s.kip1\n", kip_name);
			lv_label_set_text(lb_log, txt_buf);
			manual_system_maintenance(true);

			ptr += kip1_size;
		}
	}

out:
	emmc_gpt_free(&gpt);
out_free:
	free(pkg1);
	free(secmon);
	free(warmboot);
	free(loader);
	free(pkg2);
	free(txt_buf);
	emmc_end();
	sd_unmount();

	if (mkey >= HOS_MKEY_VER_620)
		se_aes_key_clear(8);
out_end:
	// Enable buttons.
	nyx_window_toggle_buttons(win, false);

	return LV_RESULT_OK;
}

/// Column that stacks tool sections
static lv_obj_t *_create_tools_column(lv_obj_t *parent)
{
	lv_obj_t *col = nyx_cont_create(parent);
	lv_obj_set_width(col, (LV_HOR_RES / 9) * 4);
	lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_style_pad_row(col, LV_DPI / 6, 0);
	lv_obj_set_style_pad_bottom(col, LV_DPI / 4, 0);

	return col;
}

/// Section of tool rows
static lv_obj_t *_create_tools_section(lv_obj_t *col, const char *title)
{
	lv_obj_t *section = nyx_section_create(col, title, LV_PCT(100));
	lv_obj_set_style_pad_row(section, LV_DPI / 25, 0);

	return section;
}

/// Section of the classic layout
static lv_obj_t *_create_classic_section(lv_obj_t *parent, const char *title)
{
	return nyx_section_create(parent, title, (LV_HOR_RES / 9) * 4);
}

/// Button of the classic layout with a hint under it
static lv_obj_t *_create_classic_btn(lv_obj_t *section, const char *text, const char *hint, nyx_action_t action, bool first)
{
	lv_obj_t *btn = nyx_btn_create(section, text, action);
	nyx_btn_bg_transp(btn);
	if (!first)
		lv_obj_set_style_margin_top(btn, LV_DPI / 5, 0);
	nyx_hint_create(section, hint);

	return btn;
}

static void _set_classic_tab_flex(lv_obj_t *parent)
{
	lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_ROW_WRAP);
	lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
	lv_obj_set_style_pad_top(parent, LV_DPI / 4, 0);
}

static void _create_tools_classic_emmc_sd_usb(lv_obj_t *parent)
{
	_set_classic_tab_flex(parent);

	lv_obj_t *h1 = _create_classic_section(parent, "Backup & Restore");
	_create_classic_btn(h1, SYMBOL_UPLOAD"  Backup eMMC",
		"Save eMMC or emuMMC partitions, or a full raw image, to the SD card.", create_window_backup_restore_tool, true);
	lv_obj_t *btn = _create_classic_btn(h1, SYMBOL_DOWNLOAD"  Restore eMMC",
		"Write a backup from the SD card back to the eMMC or emuMMC.", create_window_backup_restore_tool, false);
	nyx_obj_set_idx(btn, 1);

	lv_obj_t *h2 = _create_classic_section(parent, "SD Partitions & USB");
	btn = _create_classic_btn(h2, SYMBOL_SD"  Partition SD Card",
		"Make room for #C7EA46 emuMMC#, #C7EA46 Android# and #C7EA46 Linux#. Hold it to manage the eMMC partitions instead.", create_window_sd_partition_manager, true);
	nyx_obj_set_long_action(btn, create_window_emmc_partition_manager);
	_create_classic_btn(h2, SYMBOL_USB"  USB Tools",
		"Mount the SD, eMMC or emuMMC over USB, or use the console as a gamepad.", _create_window_usb_tools, false);
}

static void _create_tools_classic_arc_rcm_pkg12(lv_obj_t *parent)
{
	_set_classic_tab_flex(parent);

	lv_obj_t *h1 = _create_classic_section(parent, "Misc");
	_create_classic_btn(h1, SYMBOL_DIRECTORY"  Fix Archive Bit",
		"Fix the archive bit on every folder. #FF8000 Use this when HOS reports corrupted data.#", _create_window_unset_abit_tool, true);
	_create_classic_btn(h1, SYMBOL_KEYBOARD"  Calibrate Touchscreen",
		"Fix taps that land off target in Nyx and HOS.", _create_mbox_fix_touchscreen, false);

	lv_obj_t *h2 = _create_classic_section(parent, "Others");

	lv_obj_t *btn = lv_button_create(h2);
	nyx_create_onoff_button(h2, btn, SYMBOL_REFRESH"  AutoRCM", _create_mbox_autorcm_status, hekate_bg != NULL);
	lv_obj_set_checked(btn, get_set_autorcm_status(false));
	nyx_generic_onoff_toggle(btn);
	if (h_cfg.rcm_patched)
		lv_obj_set_disabled(btn, true);
	autorcm_btn = btn;
	nyx_hint_create(h2, h_cfg.rcm_patched ?
		"Enter RCM without a jig. #FF8000 Not available on patched units.#" :
		"Enter RCM without a jig. #FF3C28 It needs a custom bootloader to boot.#");

	_create_classic_btn(h2, SYMBOL_MODULES"  Dump Package1/2",
		"Save and decrypt package1 and package2 from the eMMC, split into their parts.", _create_window_dump_pk12_tool, false);
}

static void _create_tools_classic_files(lv_obj_t *parent)
{
	_set_classic_tab_flex(parent);

	lv_obj_t *h1 = _create_classic_section(parent, "Files");
	_create_classic_btn(h1, SYMBOL_DIRECTORY"  File Browser",
		"Browse and edit the files on the SD card.", create_window_file_browser, true);

	lv_obj_t *h2 = _create_classic_section(parent, "Checks");
	_create_classic_btn(h2, SYMBOL_OK"  Boot Check",
		"Check that your Atmosphère supports the firmware on the sysMMC and the emuMMC.", create_window_boot_check, true);
}

/// Tools tab of the classic layout
static void _create_tab_tools_classic(lv_obj_t *parent)
{
	lv_obj_set_scrollable(parent, false);

	lv_obj_t *tv = lv_tabview_create(parent);
	lv_tabview_set_tab_bar_position(tv, LV_DIR_BOTTOM);
	lv_tabview_set_tab_bar_size(tv, LV_DPI / 2);
	lv_obj_set_size(tv, LV_HOR_RES, LV_PCT(100));
	lv_obj_set_scrollable(lv_tabview_get_content(tv), false);

	lv_obj_t *tab1 = lv_tabview_add_tab(tv, "eMMC "SYMBOL_DOT" SD Partitions "SYMBOL_DOT" USB");
	lv_obj_t *tab2 = lv_tabview_add_tab(tv, "Arch bit "SYMBOL_DOT" RCM "SYMBOL_DOT" Touch "SYMBOL_DOT" Pkg1/2");
	lv_obj_t *tab3 = lv_tabview_add_tab(tv, "Files "SYMBOL_DOT" Boot Check");

	lv_obj_t *tab_bar = lv_tabview_get_tab_bar(tv);
	for (u32 i = 0; i < lv_obj_get_child_count(tab_bar); i++)
		lv_obj_set_style_border_side(lv_obj_get_child(tab_bar, i), LV_BORDER_SIDE_TOP, 0);

	_create_tools_classic_emmc_sd_usb(tab1);
	_create_tools_classic_arc_rcm_pkg12(tab2);
	_create_tools_classic_files(tab3);

	lv_tabview_set_active(tv, 0, LV_ANIM_OFF);
}

void create_tab_tools(lv_obj_t *parent)
{
	if (n_cfg.classic)
	{
		_create_tab_tools_classic(parent);
		return;
	}

	lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
	lv_obj_set_style_pad_top(parent, LV_DPI / 6, 0);

	lv_obj_t *col_l = _create_tools_column(parent);
	lv_obj_t *col_r = _create_tools_column(parent);

	lv_obj_t *h1 = _create_tools_section(col_l, "Backup & Restore");

	nyx_link_row_create(h1, SYMBOL_UPLOAD, "Backup eMMC", "Save partitions or full images.", create_window_backup_restore_tool);
	lv_obj_t *btn = nyx_link_row_create(h1, SYMBOL_DOWNLOAD, "Restore eMMC", "Write a backup back to the eMMC or emuMMC.", create_window_backup_restore_tool);
	nyx_obj_set_idx(btn, 1);

	lv_obj_t *h2 = _create_tools_section(col_l, "SD Card");

	btn = nyx_link_row_create(h2, SYMBOL_SD, "Partition SD Card", "Make room for #C7EA46 emuMMC#, #C7EA46 Android# and #C7EA46 Linux#.", create_window_sd_partition_manager);
	nyx_obj_set_long_action(btn, create_window_emmc_partition_manager);
	nyx_link_row_create(h2, SYMBOL_DIRECTORY, "File Browser", "Browse and edit the files on the SD card.", create_window_file_browser);
	nyx_link_row_create(h2, SYMBOL_FILE_ARC, "Fix Archive Bit", "Use this when HOS reports corrupted data.", _create_window_unset_abit_tool);

	lv_obj_t *h3 = _create_tools_section(col_r, "USB & Checks");

	nyx_link_row_create(h3, SYMBOL_USB, "USB Tools", "Mount storage or use it as a gamepad.", _create_window_usb_tools);
	nyx_link_row_create(h3, SYMBOL_OK, "Boot Check", "Check Atmosphère against the firmware.", create_window_boot_check);

	lv_obj_t *h4 = _create_tools_section(col_r, "Advanced");

	nyx_link_row_create(h4, SYMBOL_MODULES, "Dump Package1/2", "Save package1 and package2 from the eMMC.", _create_window_dump_pk12_tool);
	nyx_link_row_create(h4, SYMBOL_SHUFFLE, "KFuses", "Save the KFuses to the SD card.", create_window_kfuse_dump);
	bool lockpick = lockpick_exists_check();
	btn = nyx_link_row_create(h4, SYMBOL_KEY, "Lockpick", lockpick ? "Derive the console keys." : "#FFDD00 Lockpick_RCM.bin is missing or old.#", create_mbox_lockpick);
	lv_obj_set_disabled(btn, !lockpick);
	nyx_link_row_create(h4, SYMBOL_KEYBOARD, "Calibrate Touch", "Fix taps that land off target.", _create_mbox_fix_touchscreen);

	if (!h_cfg.rcm_patched)
	{
		lv_obj_t *btn_rcm = lv_button_create(h4);
		nyx_create_onoff_button(h4, btn_rcm, SYMBOL_REFRESH"  AutoRCM", _create_mbox_autorcm_status, hekate_bg != NULL);
		lv_obj_set_checked(btn_rcm, get_set_autorcm_status(false));
		nyx_generic_onoff_toggle(btn_rcm);
		autorcm_btn = btn_rcm;

		lv_obj_t *hint = nyx_hint_create(h4, "Enter RCM without a jig. #FF3C28 It needs a custom bootloader to boot.#");
		lv_obj_set_style_pad_hor(hint, LV_DPI / 4, 0);
	}
}
