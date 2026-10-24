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

#include <bdk.h>
#include <bt/bt.h>

#include "gui.h"
#include "gui_bt.h"
#include "../config.h"
#include "../hos/hos.h"
#include "../hos/hos_save.h"
#include "../hos/hos_save_fs.h"
#include "fe_emummc_tools.h"

#define BT_PAIRING_PATH "bootloader/bluetooth.bin"

static bt_pairing_t bt_pairing;
static bool bt_pairing_dirty;
static bool bt_start_failed;
static u8   bt_rail_sides;
static lv_task_t *bt_poll_task;

// Mount the SD card unless it is already mounted.
static bool _bt_sd_begin(bool *mounted_here)
{
	*mounted_here = false;
	if (sd_get_card_mounted())
		return true;

	if (sd_mount())
		return false;

	*mounted_here = true;

	return true;
}

static void _bt_sd_end(bool mounted_here)
{
	if (mounted_here)
		sd_unmount();
}

static void _bt_poll(void *param)
{
	bt_poll();
}

static void _bt_try_start()
{
	if (!n_cfg.bt_enable || bt_is_running() || bt_start_failed || !bt_pairing.count)
		return;

	// The module and the firmware patch live on the card.
	bool mounted_here;
	if (!_bt_sd_begin(&mounted_here))
		return;

	int res = bt_start(&bt_pairing);
	_bt_sd_end(mounted_here);

	if (res)
	{
		bt_start_failed = true;
		return;
	}

	if (!bt_poll_task)
		bt_poll_task = lv_task_create(_bt_poll, 2, LV_TASK_PRIO_MID, NULL);
}

static void _bt_stop()
{
	bt_stop();

	if (bt_poll_task)
	{
		lv_task_del(bt_poll_task);
		bt_poll_task = NULL;
	}
}

static void _bt_pairing_save()
{
	bool mounted_here;
	if (!bt_pairing_dirty || !_bt_sd_begin(&mounted_here))
		return;

	if (!sd_save_to_file(&bt_pairing, sizeof(bt_pairing), BT_PAIRING_PATH))
		bt_pairing_dirty = false;

	_bt_sd_end(mounted_here);
}

static bool _bt_pairing_init_local()
{
	if (bt_pairing.magic == BT_PAIRING_MAGIC)
		return true;

	if (hos_dump_cal0())
		return false;

	nx_emmc_cal0_t *cal0 = (nx_emmc_cal0_t *)cal0_buf;

	memset(&bt_pairing, 0, sizeof(bt_pairing));
	bt_pairing.magic = BT_PAIRING_MAGIC;
	for (u32 i = 0; i < 6; i++)
		bt_pairing.local_addr[i] = cal0->bd_mac[5 - i];

	return true;
}

// Adds a record. A key read from the controller itself is current and replaces the others of that address. Keys
// from HOS are candidates, sysMMC and emuMMC can disagree, so they are kept side by side. A record without a type
// takes the type already known for that address.
static bool _bt_pairing_store(bt_hci_key_t *key_in, bool current)
{
	bt_hci_key_t key = *key_in;
	bool changed = false;

	for (u32 i = 0; i < bt_pairing.count; i++)
		if (!key.type && !memcmp(bt_pairing.keys[i].addr, key.addr, 6))
			key.type = bt_pairing.keys[i].type;

	if (current)
	{
		for (u32 i = 0; i < bt_pairing.count;)
		{
			if (!memcmp(bt_pairing.keys[i].addr, key.addr, 6) && memcmp(bt_pairing.keys[i].key, key.key, 16))
			{
				memmove(&bt_pairing.keys[i], &bt_pairing.keys[i + 1], (bt_pairing.count - i - 1) * sizeof(key));
				bt_pairing.count--;
				changed = true;
			}
			else
				i++;
		}
	}

	u32 idx;
	for (idx = 0; idx < bt_pairing.count; idx++)
		if (!memcmp(bt_pairing.keys[idx].addr, key.addr, 6) && !memcmp(bt_pairing.keys[idx].key, key.key, 16))
			break;

	if (idx < bt_pairing.count && !memcmp(&bt_pairing.keys[idx], &key, sizeof(key)))
		return changed;

	if (idx == BT_HCI_MAX_KEYS)
	{
		memmove(&bt_pairing.keys[0], &bt_pairing.keys[1], (BT_HCI_MAX_KEYS - 1) * sizeof(key));
		idx = BT_HCI_MAX_KEYS - 1;
	}
	else if (idx == bt_pairing.count)
		bt_pairing.count++;

	bt_pairing.keys[idx] = key;

	return true;
}

static bool _bt_pairing_add(const jc_bt_conn_t *conn)
{
	bt_hci_key_t key;

	// Only pairings made with this console can reconnect to it.
	for (u32 i = 0; i < 6; i++)
		if (conn->host_mac[i] != bt_pairing.local_addr[5 - i])
			return false;

	for (u32 i = 0; i < 6; i++)
		key.addr[i] = conn->mac[5 - i];
	memcpy(key.key, conn->ltk, sizeof(key.key));
	key.type = conn->type;

	return _bt_pairing_store(&key, true);
}

#define HOS_BT_COUNT_OFF   0x8060
#define HOS_BT_DEVICES_OFF 0x8070
#define HOS_BT_DEVICE_SIZE 0x200
#define HOS_BT_DEVICES_MAX 10

static void _bt_sha256(void *hash, const void *data, u32 size)
{
	se_sha_hash_256_oneshot(hash, data, size);
}

// Takes the controllers HOS paired on this console, from the settings save of the sysMMC or of a raw emuMMC.
static bool _bt_import_hos(u32 emu_sector)
{
	u32 img_size;
	u8 *img = hos_system_save_read(HOS_SAVE_SYSTEM_SETTINGS, emu_sector, &img_size);
	if (!img)
		return false;

	bool changed = false;
	save_fs_t fs;
	u8 *file = NULL;
	u32 file_size = 0;
	if (!save_fs_open(&fs, img, img_size, _bt_sha256) && !save_fs_read_file(&fs, NULL, &file, &file_size) &&
		file_size >= HOS_BT_DEVICES_OFF + HOS_BT_DEVICES_MAX * HOS_BT_DEVICE_SIZE)
	{
		u32 count = MIN(*(u32 *)(file + HOS_BT_COUNT_OFF), HOS_BT_DEVICES_MAX);
		for (u32 i = 0; i < count; i++)
		{
			const u8 *dev = file + HOS_BT_DEVICES_OFF + i * HOS_BT_DEVICE_SIZE;
			u16 vid = dev[0x40] | (dev[0x41] << 8);
			u16 pid = dev[0x42] | (dev[0x43] << 8);

			// Skip records without a link key and pads of other vendors, their input is not understood.
			if (!dev[0x39] || (vid && vid != 0x057E))
				continue;

			// HOS keeps the address and the link key in the reverse byte order of HCI.
			bt_hci_key_t key;
			for (u32 j = 0; j < 6; j++)
				key.addr[j] = dev[5 - j];
			for (u32 j = 0; j < 16; j++)
				key.key[j] = dev[0x29 + 15 - j];

			// Without a PID the controller reports its type once it connects.
			key.type = pid == 0x2006 ? JC_ID_L : (pid == 0x2007 ? JC_ID_R : (pid == 0x2009 ? JC_ID_PRO : 0));

			changed |= _bt_pairing_store(&key, false);
		}
	}

	free(file);
	save_fs_close(&fs);
	free(img);

	return changed;
}

// Remembers the type a controller reported, so the next connection skips asking.
static void _bt_pairing_learn_types()
{
	u32 conn_count = 0;
	bt_hci_conn_t *conns = bt_get_conns(&conn_count);
	for (u32 i = 0; i < conn_count; i++)
	{
		if (!conns[i].active || !conns[i].type)
			continue;

		for (u32 k = 0; k < bt_pairing.count; k++)
		{
			if (!bt_pairing.keys[k].type && !memcmp(bt_pairing.keys[k].addr, conns[i].addr, 6))
			{
				bt_pairing.keys[k].type = conns[i].type;
				bt_pairing_dirty = true;
			}
		}
	}
}

static void _bt_pairing_check()
{
	u8 sides = jc_rail_connected();
	u8 added = sides & ~bt_rail_sides;
	bt_rail_sides = sides;

	if (!added || !n_cfg.bt_enable || !_bt_pairing_init_local())
		return;

	// Pairing records are only readable over the rails.
	bool l_hos = false, r_hos = false;
	jc_gamepad_rpt_t *pad = jc_get_bt_pairing_info(&l_hos, &r_hos);
	if (!pad)
		return;

	bool changed = false;
	if ((added & JC_ID_L) && l_hos && pad->bt_conn_l.type)
		changed |= _bt_pairing_add(&pad->bt_conn_l);
	if ((added & JC_ID_R) && r_hos && pad->bt_conn_r.type)
		changed |= _bt_pairing_add(&pad->bt_conn_r);

	if (!changed)
		return;

	bt_pairing_dirty = true;
	bt_set_pairing(&bt_pairing);
}

static void _bt_maintenance(void *param)
{
	_bt_pairing_check();
	_bt_pairing_learn_types();
	_bt_pairing_save();
	_bt_try_start();
}

void nyx_bt_init()
{
	u32 size = 0;
	bt_pairing_t *saved = NULL;
	bool mounted_here;
	if (_bt_sd_begin(&mounted_here))
	{
		saved = sd_file_read(BT_PAIRING_PATH, &size);
		_bt_sd_end(mounted_here);
	}

	if (saved && size == sizeof(bt_pairing_t) && saved->magic == BT_PAIRING_MAGIC && saved->count <= BT_HCI_MAX_KEYS)
		memcpy(&bt_pairing, saved, sizeof(bt_pairing));
	free(saved);

	// Controllers paired in HOS, on the sysMMC and on an emuMMC, can connect here too.
	if (n_cfg.bt_enable && _bt_pairing_init_local() && _bt_sd_begin(&mounted_here))
	{
		emummc_cfg_t emu;
		load_emummc_cfg(&emu);
		free(emu.path);
		free(emu.nintendo_path);

		bool changed = _bt_import_hos(0);
		if (emu.enabled && emu.sector)
			changed |= _bt_import_hos(emu.sector);
		_bt_sd_end(mounted_here);

		if (changed)
		{
			bt_pairing_dirty = true;
			_bt_pairing_save();
		}
	}

	_bt_try_start();

	lv_task_create(_bt_maintenance, 250, LV_TASK_PRIO_LOWEST, NULL);
}

void nyx_bt_set_enabled(bool enable)
{
	n_cfg.bt_enable = enable;
	bt_start_failed = false;

	// Read the pairing of Joy-Cons that are already attached.
	bt_rail_sides = 0;

	if (enable)
		_bt_try_start();
	else
		_bt_stop();
}

u32 nyx_bt_paired_count()
{
	return bt_pairing.count;
}
