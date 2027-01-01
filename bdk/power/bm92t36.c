/*
 * USB-PD driver for Nintendo Switch's TI BM92T36
 *
 * Copyright (c) 2020-2026 CTCaer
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

#include "bm92t36.h"
#include <power/bq24193.h>
#include <soc/fuse.h>
#include <soc/gpio.h>
#include <soc/i2c.h>
#include <soc/pinmux.h>
#include <soc/t210.h>
#include <soc/timer.h>
#include <utils/util.h>

#define ALERT_STATUS_REG    0x2
#define STATUS1_REG         0x3
#define STATUS2_REG         0x4
#define COMMAND_REG         0x5
#define CONFIG1_REG         0x6
#define DEV_CAPS_REG        0x7
#define READ_PDOS_SRC_REG   0x8
#define CONFIG2_REG         0x17
#define DP_STATUS_REG       0x18
#define DP_ALERT_EN_REG     0x19
#define VENDOR_CONFIG_REG   0x1A
#define AUTO_NGT_FIXED_REG  0x20
#define AUTO_NGT_BATT_REG   0x23
#define SYS_CONFIG1_REG     0x26
#define SYS_CONFIG2_REG     0x27
#define CURRENT_PDO_REG     0x28
#define CURRENT_RDO_REG     0x2B
#define ALERT_ENABLE_REG    0x2E
#define SYS_CONFIG3_REG     0x2F
#define SET_RDO_REG         0x30
#define PDOS_SNK_REG        0x33
#define PDOS_SRC_PROV_REG   0x3C
#define FW_TYPE_REG         0x4B
#define FW_REVISION_REG     0x4C
#define MAN_ID_REG          0x4D
#define DEV_ID_REG          0x4E
#define REV_ID_REG          0x4F
#define INCOMING_VDM_REG    0x50
#define OUTGOING_VDM_REG    0x60

#define STATUS1_INSERT      BIT(7)  // Cable inserted.

#define VER_36     0x36
#define MAN_ROHM  0x4B5
#define DEV_BM92T 0x3B0

#define PDO_TYPE_FIXED  0
#define PDO_TYPE_BATT   1
#define PDO_TYPE_VAR    2
#define PDO_TYPE_APDO   3

typedef struct _pd_object_t {
	unsigned int amp:10;
	unsigned int volt:10;
	unsigned int info:10;
	unsigned int type:2;
} __attribute__((packed)) pd_object_t;

static int _bm92t36_read_reg(u8 *buf, u32 size, u32 reg)
{
	memset(buf, 0, size);
	return i2c_recv_buf_big(buf, size, I2C_1, BM92T36_I2C_ADDR, reg);
}

int bm92t36_get_version(u32 *value)
{
	u8 buf[2];
	u16 version, man, dev;
	_bm92t36_read_reg(buf, 2, FW_TYPE_REG);
	version = (buf[0] << 4) | buf[1];
	_bm92t36_read_reg(buf, 2, MAN_ID_REG);
	man = (buf[1] << 8) | buf[0];
	_bm92t36_read_reg(buf, 2, DEV_ID_REG);
	dev = (buf[1] << 8) | buf[0];
	if (value)
		*value = (dev << 16) | version;

	if (version == VER_36 && man == MAN_ROHM && dev == DEV_BM92T)
	 	return 0;
	else
		return 1;
}

void bm92t36_get_source_info(bool *inserted, usb_pd_objects_t *usb_pd)
{
	u8 buf[32];
	pd_object_t pdos[7];

	if (inserted)
	{
		_bm92t36_read_reg(buf, 2, STATUS1_REG);
		*inserted = (buf[0] & STATUS1_INSERT) ? true : false;
	}

	if (usb_pd)
	{
		_bm92t36_read_reg(buf, 29, READ_PDOS_SRC_REG);
		memcpy(pdos, &buf[1], 28);

		memset(usb_pd, 0, sizeof(usb_pd_objects_t));
		usb_pd->pdo_no = buf[0] / sizeof(pd_object_t);

		if (usb_pd->pdo_no > 7)
			usb_pd->pdo_no = 7;

		u32 idx = 0;
		for (u32 i = 0; i < usb_pd->pdo_no; i++)
		{
			// Parse fixed type pdos only.
			if (pdos[i].type != PDO_TYPE_FIXED)
				continue;

			usb_pd->pdos[idx].amperage =  pdos[i].amp  * 10;
			usb_pd->pdos[idx].voltage  = (pdos[i].volt * 50) / 1000;
			idx++;
		}
		usb_pd->pdo_no = idx;

		_bm92t36_read_reg(buf, 5, CURRENT_PDO_REG);
		memcpy(pdos, &buf[1], 4);
		usb_pd->selected_pdo.amperage =  pdos[0].amp  * 10;
		usb_pd->selected_pdo.voltage  = (pdos[0].volt * 50) / 1000;
	}
}

#define ALERT_CMD_DONE      BIT(2)
#define ALERT_VDM_RECEIVED  BIT(11)
#define ALERT_CONTRACT      BIT(12)
#define ALERT_SRC_PLUGIN    BIT(13)

#define STATUS1_LAST_CMD(s) (((s) >> 4) & 7)
#define STATUS1_DATA_ROLE(s) (((s) >> 8) & 3)
#define STATUS1_ROLE_DFP    2
#define STATUS1_VSAFE       BIT(10)
#define STATUS1_SRC_MODE    BIT(12)
#define STATUS1_SPDSNK      BIT(14)

#define STATUS2_OTG_INSERT  BIT(13)

#define DP_STATUS_EN        BIT(15)

#define CONFIG1_SPDSRC_MASK (3 << 14)
#define VCONFIG_OCP_DISABLE BIT(2)

#define CMD_PS_RDY          0x0505
#define CMD_SEND_RDO        0x0707
#define CMD_SYS_RESET       0x0D0D
#define CMD_SEND_VDM        0x1111
#define CMD_ACCEPT_VDM      0x1616
#define CMD_DR_SWAP         0x1818
#define CMD_DP_ENTER_MODE   0x3131
#define CMD_DP_CFG_HPD      0x3636
#define CMD_DP_EXIT         0x3B3B

#define VDO_DP_UFP_D        BIT(0)
#define VDO_DP_U_UFP_D      BIT(1)
#define VDO_DP_SUPPORT      BIT(2)
#define VDO_DP_PIN_C        BIT(2)
#define VDO_DP_PIN_D        BIT(3)
#define VDO_DP_RECEPTACLE   BIT(6)

#define VDM_ACK             0x40
#define VDM_CMD_DISC_SVID   0x02
#define VDM_CMD_DISC_MODE   0x03
#define SVID_DP             0xFF01

#define PDO_INFO_USB_COMM   BIT(6)

#define VID_NINTENDO        0x057E
#define PID_NIN_DOCK        0x2003
#define IDH_PTYPE_AMA       5

#define VDM_NCMD_LED_CONTROL  0x01
#define VDM_NCMD_DEVICE_STATE 0x16
#define VDM_NCMD_HUB_CONTROL  0x20
#define VDM_ND_BUSY           BIT(0)
#define VDM_ND_DOCK           2

#define DOCK_CHARGE_MA      1200

static u32 _pd_input_limit_ma(u32 volt_mv, u32 amp_ma)
{
	u32 limit;

	switch (volt_mv)
	{
	case 5000:
	case 9000:
		limit = 2000;
		break;
	case 12000:
		limit = 1500;
		break;
	default:
		limit = 1200;
		break;
	}

	return MIN(limit, amp_ma);
}

static void _input_limit_update(u16 status1)
{
	u8 buf[5];
	pd_object_t pdo;

	if (!(status1 & STATUS1_INSERT) || !(status1 & STATUS1_SPDSNK))
		return;

	if (_bm92t36_read_reg(buf, sizeof(buf), CURRENT_PDO_REG))
		return;
	memcpy(&pdo, &buf[1], 4);

	u32 mv = pdo.type == PDO_TYPE_FIXED ? pdo.volt * 50 : 0;
	u32 ma = pdo.type == PDO_TYPE_FIXED ? pdo.amp * 10 : 0;
	if (!mv || !ma)
		return;

	u32 limit = _pd_input_limit_ma(mv, ma);

	bq24193_set_input_current_limit(limit);
}

enum
{
	DOCK_IDLE,
	DOCK_RESET_WAIT,
	DOCK_SRC_WAIT,
	DOCK_RDO,
	DOCK_PS_RDY,
	DOCK_DR_SWAP,
	DOCK_DISC_ID,
	DOCK_DISC_ID_READ,
	DOCK_DISC_SVID,
	DOCK_DISC_SVID_READ,
	DOCK_DISC_MODE,
	DOCK_DISC_MODE_READ,
	DOCK_NIN_MODE,
	DOCK_NIN_MODE_READ,
	DOCK_DP_ENTER,
	DOCK_DP_CFG,
	DOCK_DP_CFG_DONE,
	DOCK_ND_QUERY,
	DOCK_ND_QUERY_READ,
	DOCK_ND_LED,
	DOCK_ND_LED_READ,
	DOCK_ND_HUB_SEND,
	DOCK_ND_HUB,
	DOCK_ND_HUB_READ,
	DOCK_READY,
	DOCK_NOT_DOCK,
	DOCK_FAILED
};

static struct
{
	u32  state;
	u32  wait_mask;
	u32  deadline;
	u32  not_before;
	u16  alerts;
	bool reset_done;
	u32  insert_time;
	bool generic;
	bool sourcing;
	bool silent;
	bool negotiated;
	bool restore_cfg;
	u32  reset_time;
	bool alert_ready;
	u32  next_check;
	u32  hub_retries;
	u32  fail_since;
	u32  retry_at;
	u32  lanes;
} dock;

static const u8 vdm_discover_id[]   = { OUTGOING_VDM_REG, 4, 0x01, 0x80, 0x00, 0xFF };
static const u8 vdm_enter_nin[]     = { OUTGOING_VDM_REG, 4, 0x04, 0x81, 0x7E, 0x05 };
static const u8 vdm_discover_svid[] = { OUTGOING_VDM_REG, 4, 0x02, 0x80, 0x00, 0xFF };
static const u8 vdm_discover_dp[]   = { OUTGOING_VDM_REG, 4, 0x03, 0x80, 0x01, 0xFF };

// Nintendo dock commands: request, unstructured, Nintendo SVID, then read or write, host, command and arguments
static const u8 vdm_nd_query[]  = { OUTGOING_VDM_REG, 8, 0x00, 0x00, 0x7E, 0x05, 0, 1, VDM_NCMD_DEVICE_STATE, 0 };
static const u8 vdm_nd_hub_on[] = { OUTGOING_VDM_REG, 8, 0x00, 0x00, 0x7E, 0x05, 1, 1, VDM_NCMD_HUB_CONTROL, 0 };
// LED on: fade 64, no off or on time, duty 128
static const u8 vdm_nd_led_on[] = { OUTGOING_VDM_REG, 12, 0x00, 0x00, 0x7E, 0x05, 1, 1, VDM_NCMD_LED_CONTROL, 0, 64, 0, 0, 128 };

static u16 _bm92t36_read16(u32 reg)
{
	u8 buf[2];
	_bm92t36_read_reg(buf, 2, reg);

	return buf[0] | (buf[1] << 8);
}

static int _bm92t36_write(const u8 *buf, u32 size)
{
	return i2c_send_buf_big(I2C_1, BM92T36_I2C_ADDR, buf, size);
}

static void _bm92t36_write16(u32 reg, u16 val)
{
	u8 buf[3] = { reg, val & 0xFF, val >> 8 };
	_bm92t36_write(buf, sizeof(buf));
}

static void _bm92t36_cmd(u16 cmd)
{
	_bm92t36_read16(ALERT_STATUS_REG);
	dock.alerts = 0;
	_bm92t36_write16(COMMAND_REG, cmd);
}

static void _dock_wait(u32 next, u32 mask, u32 timeout_ms)
{
	dock.state     = next;
	dock.wait_mask = mask;
	dock.deadline  = get_tmr_ms() + timeout_ms;
}

// Ends the attempt as no dock for generic devices, failed for the Nintendo dock
static void _dock_fail()
{
	dock.state = dock.generic ? DOCK_NOT_DOCK : DOCK_FAILED;
}

static u32 _dock_read_source(bool *is_dock, bool *usb_comm)
{
	u8 buf[29];
	pd_object_t pdos[7];

	_bm92t36_read_reg(buf, sizeof(buf), READ_PDOS_SRC_REG);
	memcpy(pdos, &buf[1], 28);

	u32 count = buf[0] / sizeof(pd_object_t);

	*is_dock  = count == 2 && pdos[1].type == PDO_TYPE_FIXED && pdos[1].volt * 50 == 15000;
	*usb_comm = count && (pdos[0].info & PDO_INFO_USB_COMM);

	return count;
}

static void _dock_send_rdo()
{
	u8 buf[29];
	pd_object_t pdos[7];

	_bm92t36_read_reg(buf, sizeof(buf), READ_PDOS_SRC_REG);
	memcpy(pdos, &buf[1], 28);

	u32 max_ma = pdos[1].amp * 10;
	u32 op_ma  = MIN(DOCK_CHARGE_MA, max_ma);

	u32 rdo = (2u << 28) | BIT(25) | BIT(24) | ((op_ma / 10) << 10) | (max_ma / 10);
	u8 msg[6] = { SET_RDO_REG, 4, rdo & 0xFF, (rdo >> 8) & 0xFF, (rdo >> 16) & 0xFF, rdo >> 24 };
	_bm92t36_write(msg, sizeof(msg));

	_bm92t36_cmd(CMD_SEND_RDO);
}

static void _dock_send_vdm(const u8 *vdm, u32 size)
{
	_bm92t36_write(vdm, size);
	_bm92t36_cmd(CMD_SEND_VDM);
}

static void _dock_discover_id()
{
	dock.negotiated = true;
	_dock_send_vdm(vdm_discover_id, sizeof(vdm_discover_id));
	_dock_wait(DOCK_DISC_ID, ALERT_VDM_RECEIVED, 1000);
}

static void _dock_dp_config()
{
	u8 caps[5];
	_bm92t36_read_reg(caps, sizeof(caps), INCOMING_VDM_REG);

	bool four = fuse_read_hw_type() == FUSE_NX_HW_TYPE_AULA;
	u8 pins   = (!dock.generic || (caps[1] & VDO_DP_RECEPTACLE)) ? caps[3] : caps[2];
	u8 first  = four ? VDO_DP_PIN_C : VDO_DP_PIN_D;
	u8 second = four ? VDO_DP_PIN_D : VDO_DP_PIN_C;
	u8 pin = (pins & first) ? first : ((pins & second) ? second : 0);

	if (caps[0] != 4 || !pin)
	{
		_dock_fail();
		return;
	}

	dock.lanes = (pin == VDO_DP_PIN_C && four) ? 4 : 2;

	u8 cfg[6] = { OUTGOING_VDM_REG, 4, VDO_DP_SUPPORT | VDO_DP_U_UFP_D,
		dock.generic ? pin : 0x00, dock.generic ? 0x00 : pin, 0x00 };
	_bm92t36_write(cfg, sizeof(cfg));

	_bm92t36_cmd(CMD_DP_CFG_HPD);
	_dock_wait(DOCK_DP_CFG_DONE, ALERT_CMD_DONE, 1000);
}

static bool _dock_reset_if_stale(u16 status1)
{
	u16 dp_status = _bm92t36_read16(DP_STATUS_REG);
	bool stale = STATUS1_DATA_ROLE(status1) == STATUS1_ROLE_DFP || (dp_status & DP_STATUS_EN) || STATUS1_LAST_CMD(status1);

	if (!stale || dock.reset_done)
		return false;

	_bm92t36_cmd(CMD_SYS_RESET);
	dock.reset_done = true;
	dock.reset_time = get_tmr_ms();
	dock.restore_cfg = true;
	dock.not_before = get_tmr_ms() + 100;
	dock.state = DOCK_RESET_WAIT;

	return true;
}

static void _dock_reset()
{
	_bm92t36_cmd(CMD_SYS_RESET);
	dock.reset_done  = true;
	dock.reset_time  = get_tmr_ms();
	dock.restore_cfg = false;
	dock.negotiated  = false;
	dock.not_before  = dock.reset_time + 100;
	dock.state       = DOCK_RESET_WAIT;
}

// Resets the controller once if DP mode is still on
static bool _dock_reset_if_dp_on()
{
	if (dock.reset_done || !(_bm92t36_read16(DP_STATUS_REG) & DP_STATUS_EN))
		return false;

	_dock_reset();
	dock.restore_cfg = true;

	return true;
}

static void _dock_restore_config()
{
	_bm92t36_read16(ALERT_STATUS_REG);
	_bm92t36_write16(VENDOR_CONFIG_REG, _bm92t36_read16(VENDOR_CONFIG_REG) & ~VCONFIG_OCP_DISABLE);
	_bm92t36_write16(CONFIG1_REG, _bm92t36_read16(CONFIG1_REG) & ~CONFIG1_SPDSRC_MASK);
}

static int _dock_result()
{
	switch (dock.state)
	{
	case DOCK_ND_QUERY:
	case DOCK_ND_QUERY_READ:
	case DOCK_ND_LED:
	case DOCK_ND_LED_READ:
	case DOCK_ND_HUB_SEND:
	case DOCK_ND_HUB:
	case DOCK_ND_HUB_READ:
	case DOCK_READY:
		return BM92T36_DOCK_DP_READY;
	case DOCK_NOT_DOCK:
		return BM92T36_DOCK_OTHER;
	case DOCK_FAILED:
		return BM92T36_DOCK_FAILED;
	default:
		return BM92T36_DOCK_NEGOTIATING;
	}
}

int bm92t36_dock_poll()
{
	u32 now = get_tmr_ms();

	if (dock.silent && now < dock.retry_at)
		return BM92T36_DOCK_NONE;

	if (!dock.alert_ready)
	{
		PINMUX_AUX(PINMUX_AUX_GPIO_PK4) = PINMUX_INPUT_ENABLE | PINMUX_TRISTATE | PINMUX_PULL_UP;
		gpio_direction_input(GPIO_PORT_K, GPIO_PIN_4);
		dock.alert_ready = true;
	}

	bool alert = !gpio_read(GPIO_PORT_K, GPIO_PIN_4);
	bool idle = dock.state == DOCK_IDLE || dock.state == DOCK_READY || dock.state == DOCK_NOT_DOCK || dock.state == DOCK_FAILED;
	bool due = dock.wait_mask ? now >= dock.deadline : (!idle && now >= dock.not_before);
	if (!alert && !due && now < dock.next_check)
		return dock.state == DOCK_IDLE ? BM92T36_DOCK_NONE : _dock_result();
	dock.next_check = now + 1000;

	u8 buf[2];
	if (_bm92t36_read_reg(buf, 2, STATUS1_REG))
	{
		if (!dock.fail_since)
			dock.fail_since = now;
		if (!dock.silent && now - dock.fail_since < 1000)
			return dock.state == DOCK_IDLE ? BM92T36_DOCK_NONE : _dock_result();

		dock.silent = true;
		dock.retry_at = now + 1000;
		dock.state = DOCK_IDLE;
		dock.wait_mask = 0;
		dock.insert_time = 0;

		return BM92T36_DOCK_NONE;
	}

	dock.fail_since = 0;
	dock.silent = false;
	u16 status1 = buf[0] | (buf[1] << 8);
	_input_limit_update(status1);
	u16 alerts = _bm92t36_read16(ALERT_STATUS_REG);
	dock.alerts |= alerts;

	if (!(status1 & STATUS1_INSERT) && dock.state != DOCK_RESET_WAIT)
	{
		if (dock.sourcing)
		{
			bq24193_disable_otg();
			dock.sourcing = false;
		}

		if (dock.negotiated)
		{
			_dock_reset();
			return BM92T36_DOCK_NONE;
		}

		dock.state = DOCK_IDLE;
		dock.generic = false;
		if (now - dock.reset_time > 3000)
			dock.reset_done = false;
		dock.insert_time = 0;
		dock.alerts = 0;

		u16 config1 = _bm92t36_read16(CONFIG1_REG);
		if (config1 & CONFIG1_SPDSRC_MASK)
			_bm92t36_write16(CONFIG1_REG, config1 & ~CONFIG1_SPDSRC_MASK);

		return BM92T36_DOCK_NONE;
	}

	if (now < dock.not_before)
		return _dock_result();

	if (dock.wait_mask)
	{
		if (!(dock.alerts & dock.wait_mask))
		{
			if (now < dock.deadline)
				return _dock_result();

			dock.wait_mask = 0;
			_dock_fail();

			return _dock_result();
		}

		dock.wait_mask = 0;
	}

	switch (dock.state)
	{
	case DOCK_IDLE:
	{
		if (!dock.insert_time)
			dock.insert_time = now;

		if ((status1 & STATUS1_SRC_MODE) && (_bm92t36_read16(STATUS2_REG) & STATUS2_OTG_INSERT))
		{
			if (_dock_reset_if_dp_on())
				break;

			if (!dock.sourcing)
			{
				bq24193_enable_otg();
				dock.sourcing = true;
			}

			dock.generic = true;
			dock.negotiated = true;
			_dock_wait(DOCK_SRC_WAIT, ALERT_SRC_PLUGIN | ALERT_CONTRACT, 3000);
			break;
		}

		bool is_dock = false, usb_comm = false;
		u32 pdos = ((status1 & STATUS1_SPDSNK) || (dock.alerts & ALERT_CONTRACT)) ? _dock_read_source(&is_dock, &usb_comm) : 0;
		if (!pdos && now - dock.insert_time < 3000)
			break;

		if (!is_dock)
		{
			if ((status1 & STATUS1_VSAFE) && !(status1 & STATUS1_SPDSNK) && !dock.reset_done)
			{
				_dock_reset();
				break;
			}

			if (!pdos || now - dock.insert_time < 1500)
			{
				if (!pdos)
					dock.state = DOCK_NOT_DOCK;
				break;
			}

			if (_dock_reset_if_dp_on())
				break;

			dock.generic = true;
			if (STATUS1_DATA_ROLE(status1) == STATUS1_ROLE_DFP)
			{
				_dock_discover_id();
				break;
			}

			if (usb_comm)
			{
				dock.state = DOCK_NOT_DOCK;
				break;
			}

			dock.negotiated = true;
			_bm92t36_cmd(CMD_DR_SWAP);
			_dock_wait(DOCK_DR_SWAP, ALERT_CMD_DONE, 1000);
			break;
		}

		if (_dock_reset_if_stale(status1))
			break;

		dock.negotiated = true;
		_dock_send_rdo();
		_dock_wait(DOCK_RDO, ALERT_CONTRACT, 1500);
		break;
	}

	case DOCK_RESET_WAIT:
		if (dock.restore_cfg)
			_dock_restore_config();
		dock.state = DOCK_IDLE;
		dock.insert_time = now;
		dock.not_before = now + 100;
		break;

	case DOCK_RDO:
		_bm92t36_cmd(CMD_PS_RDY);
		_dock_wait(DOCK_PS_RDY, ALERT_CMD_DONE, 1000);
		break;

	case DOCK_PS_RDY:
		_bm92t36_cmd(CMD_DR_SWAP);
		_dock_wait(DOCK_DR_SWAP, ALERT_CMD_DONE, 1000);
		break;

	case DOCK_SRC_WAIT:
		if (STATUS1_DATA_ROLE(status1) != STATUS1_ROLE_DFP)
		{
			_dock_fail();
			break;
		}

		_dock_discover_id();
		break;

	case DOCK_DR_SWAP:
		if (STATUS1_LAST_CMD(status1) || STATUS1_DATA_ROLE(status1) != STATUS1_ROLE_DFP)
		{
			_dock_fail();
			break;
		}

		_dock_discover_id();
		break;

	case DOCK_DISC_ID:
	case DOCK_DISC_SVID:
	case DOCK_DISC_MODE:
	case DOCK_NIN_MODE:
		_bm92t36_cmd(CMD_ACCEPT_VDM);
		_dock_wait(dock.state + 1, ALERT_CMD_DONE, 1000);
		break;

	case DOCK_DISC_ID_READ:
	{
		u8 vdm[29];
		_bm92t36_read_reg(vdm, sizeof(vdm), INCOMING_VDM_REG);

		u32 id_header = vdm[5]  | (vdm[6]  << 8) | (vdm[7]  << 16) | ((u32)vdm[8]  << 24);
		u32 product   = vdm[13] | (vdm[14] << 8) | (vdm[15] << 16) | ((u32)vdm[16] << 24);

		if (((id_header >> 27) & 7) == IDH_PTYPE_AMA && (id_header & 0xFFFF) == VID_NINTENDO && (product >> 16) == PID_NIN_DOCK)
		{
			dock.generic = false;
			_dock_send_vdm(vdm_enter_nin, sizeof(vdm_enter_nin));
			_dock_wait(DOCK_NIN_MODE, ALERT_VDM_RECEIVED, 1000);
			break;
		}

		dock.generic = true;
		_dock_send_vdm(vdm_discover_svid, sizeof(vdm_discover_svid));
		_dock_wait(DOCK_DISC_SVID, ALERT_VDM_RECEIVED, 1000);
		break;
	}

	case DOCK_DISC_SVID_READ:
	{
		u8 vdm[29];
		_bm92t36_read_reg(vdm, sizeof(vdm), INCOMING_VDM_REG);

		bool has_dp = false;
		if (vdm[1] == (VDM_ACK | VDM_CMD_DISC_SVID) && vdm[0] > 4 && vdm[0] <= 28)
			for (u32 i = 5; i + 1 < (u32)vdm[0] + 1; i += 2)
				if ((vdm[i] | (vdm[i + 1] << 8)) == SVID_DP)
					has_dp = true;

		if (!has_dp)
		{
			dock.state = DOCK_NOT_DOCK;
			break;
		}

		_dock_send_vdm(vdm_discover_dp, sizeof(vdm_discover_dp));
		_dock_wait(DOCK_DISC_MODE, ALERT_VDM_RECEIVED, 1000);
		break;
	}

	case DOCK_DISC_MODE_READ:
	{
		u8 vdm[29];
		_bm92t36_read_reg(vdm, sizeof(vdm), INCOMING_VDM_REG);

		bool ufp_d = vdm[0] > 4 && vdm[1] == (VDM_ACK | VDM_CMD_DISC_MODE) && vdm[2] == 0x80 &&
			vdm[3] == (SVID_DP & 0xFF) && vdm[4] == (SVID_DP >> 8) &&
			(vdm[5] & VDO_DP_UFP_D) && (vdm[5] & VDO_DP_SUPPORT);

		if (!ufp_d)
		{
			dock.state = DOCK_NOT_DOCK;
			break;
		}

		_bm92t36_cmd(CMD_DP_ENTER_MODE);
		_dock_wait(DOCK_DP_ENTER, ALERT_CMD_DONE, 1000);
		break;
	}

	case DOCK_NIN_MODE_READ:
	{
		u8 vdm[29];
		_bm92t36_read_reg(vdm, sizeof(vdm), INCOMING_VDM_REG);

		if (vdm[1] != 0x44 || vdm[2] != 0x81 || vdm[3] != 0x7E || vdm[4] != 0x05)
		{
			dock.state = DOCK_FAILED;
			break;
		}

		_bm92t36_cmd(CMD_DP_ENTER_MODE);
		_dock_wait(DOCK_DP_ENTER, ALERT_CMD_DONE, 1000);
		break;
	}

	case DOCK_DP_ENTER:
		_dock_dp_config();
		break;

	case DOCK_DP_CFG_DONE:
		if (STATUS1_LAST_CMD(status1))
		{
			_dock_fail();
			break;
		}

		if (dock.generic)
		{
			dock.state = DOCK_READY;
			break;
		}

		_dock_send_vdm(vdm_nd_query, sizeof(vdm_nd_query));
		_dock_wait(DOCK_ND_QUERY, ALERT_VDM_RECEIVED, 1000);
		break;

	case DOCK_ND_QUERY:
	case DOCK_ND_LED:
	case DOCK_ND_HUB:
		_bm92t36_cmd(CMD_ACCEPT_VDM);
		_dock_wait(dock.state + 1, ALERT_CMD_DONE, 1000);
		break;

	case DOCK_ND_QUERY_READ:
	{
		u8 vdm[29];
		_bm92t36_read_reg(vdm, sizeof(vdm), INCOMING_VDM_REG);

		_dock_send_vdm(vdm_nd_led_on, sizeof(vdm_nd_led_on));
		_dock_wait(DOCK_ND_LED, ALERT_VDM_RECEIVED, 1000);
		break;
	}

	case DOCK_ND_LED_READ:
		dock.hub_retries = 10;
		dock.state = DOCK_ND_HUB_SEND;
		dock.not_before = now + 500;
		break;

	case DOCK_ND_HUB_SEND:
		_dock_send_vdm(vdm_nd_hub_on, sizeof(vdm_nd_hub_on));
		_dock_wait(DOCK_ND_HUB, ALERT_VDM_RECEIVED, 1000);
		break;

	case DOCK_ND_HUB_READ:
	{
		u8 vdm[29];
		_bm92t36_read_reg(vdm, sizeof(vdm), INCOMING_VDM_REG);
		bool reply = vdm[6] == VDM_ND_DOCK && vdm[7] == VDM_NCMD_HUB_CONTROL + 1;
		if (reply && (vdm[5] & VDM_ND_BUSY) && dock.hub_retries)
		{
			dock.hub_retries--;
			dock.state = DOCK_ND_HUB_SEND;
			dock.not_before = now + 250;
			break;
		}

		dock.state = DOCK_READY;
		break;
	}

	default:
		break;
	}

	return _dock_result();
}

u32 bm92t36_dock_lanes()
{
	return dock.lanes;
}

void bm92t36_dock_end()
{
	if (dock.sourcing)
	{
		bq24193_disable_otg();
		dock.sourcing = false;
	}
}
