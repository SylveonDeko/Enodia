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

#include "bt_hci.h"
#include <input/joycon.h>
#include <mem/heap.h>
#include <soc/clock.h>
#include <soc/gpio.h>
#include <soc/pinmux.h>
#include <soc/timer.h>
#include <soc/uart.h>
#include <soc/t210.h>

#define BT_UART       UART_D
#define BT_BAUD_INIT  115200
#define BT_BAUD_OPER  3000000

#define HCI_CMD_PKT   0x01
#define HCI_ACL_PKT   0x02
#define HCI_EVT_PKT   0x04

#define HCI_OP_RESET                0x0C03
#define HCI_OP_READ_LOCAL_VERSION   0x1001
#define HCI_OP_READ_BD_ADDR         0x1009
#define HCI_OP_WRITE_SCAN_ENABLE    0x0C1A
#define HCI_OP_WRITE_CLASS_OF_DEV   0x0C24
#define HCI_OP_WRITE_PAGE_SCAN_ACT  0x0C1C
#define HCI_OP_WRITE_PAGE_SCAN_TYPE 0x0C47
#define HCI_OP_DISCONNECT           0x0406
#define HCI_OP_ACCEPT_CONN_REQ      0x0409
#define HCI_OP_REJECT_CONN_REQ      0x040A
#define HCI_OP_LINK_KEY_REPLY       0x040B
#define HCI_OP_LINK_KEY_NEG_REPLY   0x040C
#define HCI_OP_AUTH_REQUESTED       0x0411
#define HCI_OP_SET_CONN_ENCRYPT     0x0413
#define HCI_OP_WRITE_DEF_LINK_POL   0x080F
#define HCI_OP_BCM_WRITE_BD_ADDR    0xFC01
#define HCI_OP_BCM_UPDATE_BAUD      0xFC18
#define HCI_OP_BCM_DOWNLOAD_MINIDRV 0xFC2E
#define HCI_OP_BCM_LAUNCH_RAM       0xFC4E

#define HCI_EV_CONN_COMPLETE        0x03
#define HCI_EV_CONN_REQUEST         0x04
#define HCI_EV_DISCONN_COMPLETE     0x05
#define HCI_EV_AUTH_COMPLETE        0x06
#define HCI_EV_LINK_KEY_REQ         0x17
#define HCI_EV_ENCRYPT_CHANGE       0x08
#define HCI_EV_CMD_COMPLETE         0x0E

bt_hci_info_t bt_hci_info;

static bt_hci_key_t bt_keys[BT_HCI_MAX_KEYS];
static bool bt_key_failed[BT_HCI_MAX_KEYS];
static u32  bt_key_count;
static int  bt_key_last = -1;
static bool bt_running;
static u16  bt_cmd_done_op;
static u8   bt_cmd_done_status;

static u8  bt_rx[1024];
static u32 bt_rx_len;

static void _bt_hci_send_cmd(u16 opcode, const u8 *params, u8 plen)
{
	u8 pkt[4 + 255];

	pkt[0] = HCI_CMD_PKT;
	pkt[1] = opcode & 0xFF;
	pkt[2] = opcode >> 8;
	pkt[3] = plen;
	if (plen)
		memcpy(pkt + 4, params, plen);

	uart_send(BT_UART, pkt, 4 + plen);
}

#define L2CAP_CID_SIG    0x0001
#define L2CAP_CONN_REQ   0x02
#define L2CAP_CONN_RSP   0x03
#define L2CAP_CONF_REQ   0x04
#define L2CAP_CONF_RSP   0x05
#define L2CAP_DISC_REQ   0x06
#define L2CAP_DISC_RSP   0x07
#define L2CAP_INFO_REQ   0x0A
#define L2CAP_INFO_RSP   0x0B

#define L2CAP_PSM_HID_CTRL 0x0011
#define L2CAP_PSM_HID_INTR 0x0013

#define HID_DATA_INPUT   0xA1
#define HID_DATA_OUTPUT  0xA2

#define JC_RPT_SUBCMD_REPLY 0x21
#define JC_OUT_RUMBLE_SUBCMD 0x01
#define JC_SUBCMD_DEV_INFO  0x02
#define JC_SUBCMD_RPT_MODE  0x03
#define JC_SUBCMD_LEDS      0x30
#define JC_RPT_MODE_FULL    0x30

enum
{
	BT_HID_IDLE = 0,
	BT_HID_INFO_SENT,
	BT_HID_MODE_SENT,
	BT_HID_LEDS_SENT
};

bt_hci_conn_t bt_hci_conns[BT_HCI_MAX_CONNS];

static bt_hci_conn_t *_bt_conn_by_handle(u16 handle)
{
	for (u32 i = 0; i < ARRAY_SIZE(bt_hci_conns); i++)
		if (bt_hci_conns[i].active && bt_hci_conns[i].handle == handle)
			return &bt_hci_conns[i];

	return NULL;
}

static void _bt_acl_send(bt_hci_conn_t *conn, u16 cid, const u8 *data, u32 len)
{
	u8 pkt[5 + 4 + 64];

	if (len > 64)
		return;

	// First automatically flushable packet.
	u16 hdr = conn->handle | 0x2000;
	pkt[0] = HCI_ACL_PKT;
	pkt[1] = hdr & 0xFF;
	pkt[2] = hdr >> 8;
	pkt[3] = (4 + len) & 0xFF;
	pkt[4] = (4 + len) >> 8;
	pkt[5] = len & 0xFF;
	pkt[6] = len >> 8;
	pkt[7] = cid & 0xFF;
	pkt[8] = cid >> 8;
	memcpy(pkt + 9, data, len);

	uart_send(BT_UART, pkt, 9 + len);
}

static void _bt_sig_send(bt_hci_conn_t *conn, u8 code, u8 ident, const u8 *data, u16 len)
{
	u8 cmd[4 + 16];

	cmd[0] = code;
	cmd[1] = ident;
	cmd[2] = len & 0xFF;
	cmd[3] = len >> 8;
	memcpy(cmd + 4, data, len);

	_bt_acl_send(conn, L2CAP_CID_SIG, cmd, 4 + len);
}

static bt_hci_chan_t *_bt_chan_by_lcid(bt_hci_conn_t *conn, u16 lcid)
{
	if (conn->ctrl.lcid == lcid)
		return &conn->ctrl;
	if (conn->intr.lcid == lcid)
		return &conn->intr;

	return NULL;
}

static void _bt_hid_subcmd(bt_hci_conn_t *conn, u8 subcmd, u8 arg)
{
	static const u8 rumble_neutral[8] = { 0x00, 0x01, 0x40, 0x40, 0x00, 0x01, 0x40, 0x40 };
	// Output report 0x01 is declared as 48 bytes, shorter reports are ignored over Bluetooth.
	u8 out[2 + 48] = {0};

	out[0] = HID_DATA_OUTPUT;
	out[1] = JC_OUT_RUMBLE_SUBCMD;
	out[2] = conn->timer++ & 0xF;
	memcpy(out + 3, rumble_neutral, 8);
	out[11] = subcmd;
	out[12] = arg;

	_bt_acl_send(conn, conn->intr.rcid, out, sizeof(out));
}

static void _bt_hid_ready_check(bt_hci_conn_t *conn)
{
	if (conn->hid_state != BT_HID_IDLE)
		return;
	if (!conn->encrypted)
		return;
	if (!conn->ctrl.cfg_in || !conn->ctrl.cfg_out || !conn->intr.cfg_in || !conn->intr.cfg_out)
		return;

	// HOS does not always record what a pairing is, the controller reports it itself.
	if (!conn->type)
	{
		_bt_hid_subcmd(conn, JC_SUBCMD_DEV_INFO, 0);
		conn->hid_state = BT_HID_INFO_SENT;
		return;
	}

	_bt_hid_subcmd(conn, JC_SUBCMD_RPT_MODE, JC_RPT_MODE_FULL);
	conn->hid_state = BT_HID_MODE_SENT;
}

static void _bt_hid_input(bt_hci_conn_t *conn, const u8 *data, u32 len)
{
	if (len < 2 || data[0] != HID_DATA_INPUT)
		return;

	conn->rpt_len = MIN(len - 1, sizeof(conn->rpt));
	memcpy(conn->rpt, data + 1, conn->rpt_len);
	conn->rpt_count++;

	jc_bt_input(conn->type, data + 1, len - 1);

	// Device info reply: firmware version, then 1 for Joy-Con (L), 2 for Joy-Con (R), 3 for a Pro Controller.
	if (conn->hid_state == BT_HID_INFO_SENT && data[1] == JC_RPT_SUBCMD_REPLY && len > 18 && data[15] == JC_SUBCMD_DEV_INFO)
	{
		static const u8 dev_types[4] = { 0, JC_ID_L, JC_ID_R, JC_ID_PRO };
		conn->type = data[18] < 4 ? dev_types[data[18]] : 0;
		_bt_hid_subcmd(conn, JC_SUBCMD_RPT_MODE, JC_RPT_MODE_FULL);
		conn->hid_state = BT_HID_MODE_SENT;
		return;
	}

	// Once the mode switch is acknowledged, light the player LED.
	if (conn->hid_state == BT_HID_MODE_SENT && data[1] == JC_RPT_SUBCMD_REPLY && len > 15 && data[15] == JC_SUBCMD_RPT_MODE)
	{
		// Both halves form one controller, so both show player 1.
		_bt_hid_subcmd(conn, JC_SUBCMD_LEDS, 0x01);
		conn->hid_state = BT_HID_LEDS_SENT;
	}
}

static void _bt_sig_conn_req(bt_hci_conn_t *conn, u8 ident, const u8 *d)
{
	u16 psm  = d[0] | (d[1] << 8);
	u16 scid = d[2] | (d[3] << 8);
	u8 rsp[8];

	bt_hci_chan_t *chan = NULL;
	if (psm == L2CAP_PSM_HID_CTRL)
		chan = &conn->ctrl;
	else if (psm == L2CAP_PSM_HID_INTR)
		chan = &conn->intr;

	rsp[2] = d[2];
	rsp[3] = d[3];
	rsp[6] = 0;
	rsp[7] = 0;

	if (!chan)
	{
		// PSM not supported.
		rsp[0] = 0;
		rsp[1] = 0;
		rsp[4] = 0x02;
		rsp[5] = 0;
		_bt_sig_send(conn, L2CAP_CONN_RSP, ident, rsp, 8);
		return;
	}

	chan->rcid    = scid;
	chan->cfg_in  = false;
	chan->cfg_out = false;

	rsp[0] = chan->lcid & 0xFF;
	rsp[1] = chan->lcid >> 8;
	rsp[4] = 0;
	rsp[5] = 0;
	_bt_sig_send(conn, L2CAP_CONN_RSP, ident, rsp, 8);

	// Configure our direction with defaults.
	u8 conf[4] = { scid & 0xFF, scid >> 8, 0, 0 };
	_bt_sig_send(conn, L2CAP_CONF_REQ, ++conn->ident, conf, 4);
}

static void _bt_l2cap_sig(bt_hci_conn_t *conn, const u8 *d, u32 len)
{
	while (len >= 4)
	{
		u8  code  = d[0];
		u8  ident = d[1];
		u16 clen  = d[2] | (d[3] << 8);
		const u8 *p = d + 4;

		if (4u + clen > len)
			return;

		switch (code)
		{
		case L2CAP_CONN_REQ:
			if (clen >= 4)
				_bt_sig_conn_req(conn, ident, p);
			break;

		case L2CAP_CONF_REQ:
		{
			bt_hci_chan_t *chan = clen >= 4 ? _bt_chan_by_lcid(conn, p[0] | (p[1] << 8)) : NULL;
			if (!chan)
				break;

			// Accept their configuration as is.
			u8 rsp[6] = { chan->rcid & 0xFF, chan->rcid >> 8, 0, 0, 0, 0 };
			_bt_sig_send(conn, L2CAP_CONF_RSP, ident, rsp, 6);
			chan->cfg_in = true;
			_bt_hid_ready_check(conn);
			break;
		}

		case L2CAP_CONF_RSP:
		{
			bt_hci_chan_t *chan = clen >= 6 ? _bt_chan_by_lcid(conn, p[0] | (p[1] << 8)) : NULL;
			if (chan && !(p[4] | p[5]))
			{
				chan->cfg_out = true;
				_bt_hid_ready_check(conn);
			}
			break;
		}

		case L2CAP_DISC_REQ:
		{
			bt_hci_chan_t *chan = clen >= 4 ? _bt_chan_by_lcid(conn, p[0] | (p[1] << 8)) : NULL;
			if (clen >= 4)
				_bt_sig_send(conn, L2CAP_DISC_RSP, ident, p, 4);
			if (chan)
			{
				chan->rcid    = 0;
				chan->cfg_in  = false;
				chan->cfg_out = false;
				conn->hid_state = BT_HID_IDLE;
			}
			break;
		}

		case L2CAP_INFO_REQ:
		{
			// Report every information type as not supported.
			u8 rsp[4] = { p[0], p[1], 0x01, 0x00 };
			if (clen >= 2)
				_bt_sig_send(conn, L2CAP_INFO_RSP, ident, rsp, 4);
			break;
		}

		default:
			break;
		}

		d   += 4 + clen;
		len -= 4 + clen;
	}
}

static void _bt_hci_acl(const u8 *pkt, u32 len)
{
	u16 handle = (pkt[1] | (pkt[2] << 8)) & 0xFFF;
	bt_hci_conn_t *conn = _bt_conn_by_handle(handle);

	if (!conn || len < 9)
		return;

	u16 l2len = pkt[5] | (pkt[6] << 8);
	u16 cid   = pkt[7] | (pkt[8] << 8);
	const u8 *payload = pkt + 9;

	if (9u + l2len > len)
		return;

	if (cid == L2CAP_CID_SIG)
		_bt_l2cap_sig(conn, payload, l2len);
	else if (cid == conn->intr.lcid)
		_bt_hid_input(conn, payload, l2len);
}

// The sysMMC and emuMMC can hold different keys for one controller, only the latest pairing works. A key that
// failed is skipped until all keys of that address failed.
static int _bt_key_find(const u8 *addr)
{
	for (u32 pass = 0; pass < 2; pass++)
	{
		int first = -1;
		for (u32 i = 0; i < bt_key_count; i++)
		{
			if (memcmp(bt_keys[i].addr, addr, 6))
				continue;
			if (first < 0)
				first = i;
			if (!bt_key_failed[i])
				return i;
		}

		if (first < 0)
			return -1;

		for (u32 i = 0; i < bt_key_count; i++)
			if (!memcmp(bt_keys[i].addr, addr, 6))
				bt_key_failed[i] = false;
	}

	return -1;
}

static void _bt_hci_event(const u8 *evt, u32 len)
{
	u8 code = evt[1];
	const u8 *p = evt + 3;
	u8 params[22];

	switch (code)
	{
	case HCI_EV_CMD_COMPLETE:
	{
		u16 op = p[1] | (p[2] << 8);
		const u8 *r = p + 3;
		bt_cmd_done_op     = op;
		bt_cmd_done_status = r[0];
		if (op == HCI_OP_READ_LOCAL_VERSION && len >= 3 + 3 + 9 && !r[0])
		{
			bt_hci_info.hci_ver      = r[1];
			bt_hci_info.hci_rev      = r[2] | (r[3] << 8);
			bt_hci_info.lmp_ver      = r[4];
			bt_hci_info.manufacturer = r[5] | (r[6] << 8);
			bt_hci_info.lmp_subver   = r[7] | (r[8] << 8);
		}
		else if (op == HCI_OP_READ_BD_ADDR && len >= 3 + 3 + 7 && !r[0])
			memcpy(bt_hci_info.addr, r + 1, 6);
		break;
	}

	case HCI_EV_CONN_REQUEST:
	{
		int idx = _bt_key_find(p);
		memcpy(params, p, 6);

		// A Joy-Con on the rail is wired, a wireless link keeps it from switching over.
		if (idx >= 0 && !jc_is_attached(bt_keys[idx].type))
		{
			// Become master, the console is the host of the piconet.
			params[6] = 0x00;
			_bt_hci_send_cmd(HCI_OP_ACCEPT_CONN_REQ, params, 7);
		}
		else
		{
			// Rejected due to unacceptable BD_ADDR.
			params[6] = 0x0F;
			_bt_hci_send_cmd(HCI_OP_REJECT_CONN_REQ, params, 7);
		}
		break;
	}

	case HCI_EV_LINK_KEY_REQ:
	{
		int idx = _bt_key_find(p);
		memcpy(params, p, 6);
		if (idx < 0)
		{
			_bt_hci_send_cmd(HCI_OP_LINK_KEY_NEG_REPLY, params, 6);
			break;
		}

		for (u32 i = 0; i < 16; i++)
			params[6 + i] = bt_keys[idx].key[i];
		bt_key_last = idx;
		_bt_hci_send_cmd(HCI_OP_LINK_KEY_REPLY, params, 22);
		break;
	}

	case HCI_EV_AUTH_COMPLETE:
		if (!p[0])
		{
			u8 enc[3] = { p[1], p[2], 0x01 };
			_bt_hci_send_cmd(HCI_OP_SET_CONN_ENCRYPT, enc, 3);
			break;
		}
		// A stale key shows up as an authentication failure, the next attempt takes another key.
		if ((p[0] == 0x05 || p[0] == 0x06) && bt_key_last >= 0)
			bt_key_failed[bt_key_last] = true;
		break;

	case HCI_EV_ENCRYPT_CHANGE:
	{
		bt_hci_conn_t *conn = _bt_conn_by_handle((p[1] | (p[2] << 8)) & 0xFFF);
		if (conn && !p[0] && p[3])
		{
			conn->encrypted = true;
			_bt_hid_ready_check(conn);
		}
		break;
	}

	case HCI_EV_CONN_COMPLETE:
		if (p[0])
			break;
		for (u32 i = 0; i < ARRAY_SIZE(bt_hci_conns); i++)
		{
			bt_hci_conn_t *conn = &bt_hci_conns[i];
			if (conn->active)
				continue;

			memset(conn, 0, sizeof(*conn));
			conn->active    = true;
			conn->handle    = (p[1] | (p[2] << 8)) & 0xFFF;
			conn->ctrl.lcid = 0x40 + i * 2;
			conn->intr.lcid = 0x41 + i * 2;
			memcpy(conn->addr, p + 3, 6);

			int idx = _bt_key_find(conn->addr);
			conn->type = idx >= 0 ? bt_keys[idx].type : 0;

			// The host secures the link, a paired controller waits for it.
			u8 handle[2] = { p[1], p[2] };
			_bt_hci_send_cmd(HCI_OP_AUTH_REQUESTED, handle, 2);
			break;
		}
		break;

	case HCI_EV_DISCONN_COMPLETE:
	{
		bt_hci_conn_t *conn = _bt_conn_by_handle((p[1] | (p[2] << 8)) & 0xFFF);
		if (conn)
		{
			conn->active = false;
			jc_bt_input(conn->type, NULL, 0);
		}
		if (p[3] == 0x05 && bt_key_last >= 0)
			bt_key_failed[bt_key_last] = true;
		break;
	}

	default:
		break;
	}
}

static void _bt_hci_parse()
{
	while (bt_rx_len)
	{
		u32 need;

		if (bt_rx[0] == HCI_EVT_PKT)
		{
			if (bt_rx_len < 3)
				return;
			need = 3 + bt_rx[2];
		}
		else if (bt_rx[0] == HCI_ACL_PKT)
		{
			if (bt_rx_len < 5)
				return;
			need = 5 + (bt_rx[3] | (bt_rx[4] << 8));
		}
		else
		{
			// Out of sync, drop a byte.
			memmove(bt_rx, bt_rx + 1, --bt_rx_len);
			continue;
		}

		if (need > sizeof(bt_rx))
		{
			bt_rx_len = 0;
			return;
		}
		if (bt_rx_len < need)
			return;

		if (bt_rx[0] == HCI_EVT_PKT)
			_bt_hci_event(bt_rx, need);
		else
			_bt_hci_acl(bt_rx, need);

		bt_rx_len -= need;
		memmove(bt_rx, bt_rx + need, bt_rx_len);
	}
}

enum
{
	BT_INIT_POWER,
	BT_INIT_BOOT,
	BT_INIT_RESET,
	BT_INIT_BAUD,
	BT_INIT_BAUD_HOST,
	BT_INIT_MINIDRV,
	BT_INIT_MINIDRV_WAIT,
	BT_INIT_PATCH,
	BT_INIT_LAUNCH_WAIT,
	BT_INIT_LAUNCHED,
	BT_INIT_BD_ADDR,
	BT_INIT_COD,
	BT_INIT_VERSION,
	BT_INIT_READ_ADDR,
	BT_INIT_SCAN_ACT,
	BT_INIT_SCAN_TYPE,
	BT_INIT_LINK_POLICY,
	BT_INIT_SCAN,
	BT_INIT_DONE
};

static u32 bt_init_step;
static u16 bt_init_op;
static u32 bt_init_deadline;
static u8  bt_local_addr[6];
static u8 *bt_patch;
static u32 bt_patch_size;
static u32 bt_patch_pos;

static void _bt_init_cmd(u32 next, u16 opcode, const u8 *params, u8 plen)
{
	bt_init_step     = next;
	bt_init_op       = opcode;
	bt_init_deadline = get_tmr_ms() + 500;
	bt_cmd_done_op   = 0;
	_bt_hci_send_cmd(opcode, params, plen);
}

static void _bt_init_delay(u32 next, u32 ms)
{
	bt_init_step     = next;
	bt_init_op       = 0;
	bt_init_deadline = get_tmr_ms() + ms;
}

static void _bt_patch_free()
{
	free(bt_patch);
	bt_patch = NULL;
}

static void _bt_init_fail()
{
	switch (bt_init_step)
	{
	// The chip keeps its speed when the change is refused.
	case BT_INIT_BAUD_HOST:
		bt_init_step = bt_patch ? BT_INIT_MINIDRV : BT_INIT_BD_ADDR;
		break;

	// Start over on the ROM firmware, the download leaves the chip in an unknown state.
	case BT_INIT_MINIDRV_WAIT:
	case BT_INIT_PATCH:
	case BT_INIT_LAUNCH_WAIT:
		_bt_patch_free();
		bt_hci_info.patch = BT_HCI_PATCH_FAILED;
		bt_init_step = BT_INIT_POWER;
		break;

	default:
		break;
	}
}

static void _bt_init_patch_record()
{
	if (bt_patch_pos + 3 > bt_patch_size)
	{
		_bt_init_fail();
		return;
	}

	// Broadcom patch files are a stream of vendor commands: opcode, length and data.
	const u8 *rec = bt_patch + bt_patch_pos;
	u16 op  = rec[0] | (rec[1] << 8);
	u8  len = rec[2];

	if (bt_patch_pos + 3 + len > bt_patch_size)
	{
		_bt_init_fail();
		return;
	}

	bt_patch_pos += 3 + len;
	_bt_init_cmd(op == HCI_OP_BCM_LAUNCH_RAM ? BT_INIT_LAUNCH_WAIT : BT_INIT_PATCH, op, rec + 3, len);
}

static void _bt_init_step()
{
	static const u8 page_scan = 0x02;
	static const u8 cod[3] = { 0x08, 0x04, 0x00 }; // Console, game device.
	static const u8 baud[6] = { 0x00, 0x00, 0xC0, 0xC6, 0x2D, 0x00 }; // 3 Mbps.
	// Joy-Cons page in short bursts, listen 11.25 ms every 22.5 ms on both trains.
	static const u8 scan_act[4] = { 0x24, 0x00, 0x12, 0x00 };
	static const u8 scan_type = 0x01;
	// Allow role switch and sniff. Joy-Cons ask for a 15 ms sniff interval and throttle without it.
	static const u8 link_policy[2] = { 0x05, 0x00 };

	switch (bt_init_step)
	{
	case BT_INIT_POWER:
		// Hold the module in reset while the UART comes up.
		gpio_write(GPIO_PORT_H, GPIO_PIN_4, GPIO_LOW);
		uart_init(BT_UART, BT_BAUD_INIT, UART_AO_TX_HW_RX);
		bt_rx_len = 0;
		_bt_init_delay(BT_INIT_BOOT, 10);
		break;

	case BT_INIT_BOOT:
		// The module boots its ROM firmware.
		gpio_write(GPIO_PORT_H, GPIO_PIN_4, GPIO_HIGH);
		_bt_init_delay(BT_INIT_RESET, 100);
		break;

	case BT_INIT_RESET:
		_bt_init_cmd(BT_INIT_BAUD, HCI_OP_RESET, NULL, 0);
		break;

	case BT_INIT_BAUD:
		_bt_init_cmd(BT_INIT_BAUD_HOST, HCI_OP_BCM_UPDATE_BAUD, baud, sizeof(baud));
		break;

	case BT_INIT_BAUD_HOST:
		uart_init(BT_UART, BT_BAUD_OPER, UART_AO_TX_HW_RX);
		bt_rx_len = 0;
		_bt_init_delay(bt_patch ? BT_INIT_MINIDRV : BT_INIT_BD_ADDR, 0);
		break;

	case BT_INIT_MINIDRV:
		bt_hci_info.patch = BT_HCI_PATCH_LOADING;
		bt_patch_pos = 0;
		_bt_init_cmd(BT_INIT_MINIDRV_WAIT, HCI_OP_BCM_DOWNLOAD_MINIDRV, NULL, 0);
		break;

	case BT_INIT_MINIDRV_WAIT:
		_bt_init_delay(BT_INIT_PATCH, 50);
		break;

	case BT_INIT_PATCH:
		_bt_init_patch_record();
		break;

	case BT_INIT_LAUNCH_WAIT:
		_bt_init_delay(BT_INIT_LAUNCHED, 250);
		break;

	case BT_INIT_LAUNCHED:
		// The patched firmware starts at the default speed.
		_bt_patch_free();
		bt_hci_info.patch = BT_HCI_PATCH_LOADED;
		uart_init(BT_UART, BT_BAUD_INIT, UART_AO_TX_HW_RX);
		bt_rx_len = 0;
		_bt_init_delay(BT_INIT_RESET, 0);
		break;

	case BT_INIT_BD_ADDR:
		_bt_init_cmd(BT_INIT_COD, HCI_OP_BCM_WRITE_BD_ADDR, bt_local_addr, 6);
		break;

	case BT_INIT_COD:
		_bt_init_cmd(BT_INIT_VERSION, HCI_OP_WRITE_CLASS_OF_DEV, cod, 3);
		break;

	case BT_INIT_VERSION:
		_bt_init_cmd(BT_INIT_READ_ADDR, HCI_OP_READ_LOCAL_VERSION, NULL, 0);
		break;

	case BT_INIT_READ_ADDR:
		_bt_init_cmd(BT_INIT_SCAN_ACT, HCI_OP_READ_BD_ADDR, NULL, 0);
		break;

	case BT_INIT_SCAN_ACT:
		_bt_init_cmd(BT_INIT_SCAN_TYPE, HCI_OP_WRITE_PAGE_SCAN_ACT, scan_act, sizeof(scan_act));
		break;

	case BT_INIT_SCAN_TYPE:
		_bt_init_cmd(BT_INIT_LINK_POLICY, HCI_OP_WRITE_PAGE_SCAN_TYPE, &scan_type, 1);
		break;

	case BT_INIT_LINK_POLICY:
		_bt_init_cmd(BT_INIT_SCAN, HCI_OP_WRITE_DEF_LINK_POL, link_policy, sizeof(link_policy));
		break;

	case BT_INIT_SCAN:
		_bt_init_cmd(BT_INIT_DONE, HCI_OP_WRITE_SCAN_ENABLE, &page_scan, 1);
		break;
	}
}

static void _bt_init_run()
{
	if (bt_init_op)
	{
		bool done = bt_cmd_done_op == bt_init_op;
		if (!done && get_tmr_ms() < bt_init_deadline)
			return;

		bt_init_op = 0;
		if (!done || bt_cmd_done_status)
			_bt_init_fail();
	}
	else if (get_tmr_ms() < bt_init_deadline)
		return;

	if (bt_init_step == BT_INIT_DONE)
		bt_hci_info.ready = true;
	else
		_bt_init_step();
}

static void _bt_power_on()
{
	// Reset and wake lines are plain GPIOs.
	PINMUX_AUX(PINMUX_AUX_AP_WAKE_BT) = PINMUX_PULL_DOWN;
	PINMUX_AUX(PINMUX_AUX_BT_RST)     = PINMUX_PULL_DOWN;
	gpio_config(GPIO_PORT_H, GPIO_PIN_3 | GPIO_PIN_4, GPIO_MODE_GPIO);
	gpio_output_enable(GPIO_PORT_H, GPIO_PIN_3 | GPIO_PIN_4, GPIO_OUTPUT_ENABLE);

	// Keep the module awake. The wake line is active low.
	gpio_write(GPIO_PORT_H, GPIO_PIN_3, GPIO_LOW);
	gpio_write(GPIO_PORT_H, GPIO_PIN_4, GPIO_LOW);

	clock_enable_uart(BT_UART);
	pinmux_config_uart(BT_UART);
}

int bt_hci_start(const u8 *local_addr, const bt_hci_key_t *keys, u32 count, const u8 *patch, u32 patch_size)
{
	bt_hci_stop();

	bt_hci_set_keys(keys, count);
	bt_rx_len = 0;
	memset(bt_hci_conns, 0, sizeof(bt_hci_conns));
	memcpy(bt_local_addr, local_addr, 6);

	memset(&bt_hci_info, 0, sizeof(bt_hci_info));
	bt_hci_info.patch = BT_HCI_PATCH_NONE;

	// The ROM firmware lacks RF calibration and fixes, load the patch when available.
	if (patch && patch_size)
	{
		bt_patch = malloc(patch_size);
		memcpy(bt_patch, patch, patch_size);
		bt_patch_size = patch_size;
	}

	_bt_power_on();
	bt_running = true;
	bt_hci_info.running = true;
	_bt_init_delay(BT_INIT_POWER, 0);

	return 0;
}

void bt_hci_set_keys(const bt_hci_key_t *keys, u32 count)
{
	bt_key_count = MIN(count, BT_HCI_MAX_KEYS);
	memcpy(bt_keys, keys, bt_key_count * sizeof(bt_hci_key_t));
	memset(bt_key_failed, 0, sizeof(bt_key_failed));
	bt_key_last = -1;
}

void bt_hci_poll()
{
	if (!bt_running)
		return;

	// A length of 0 would read without limit.
	if (bt_rx_len == sizeof(bt_rx))
		bt_rx_len = 0;

	u32 n = uart_recv(BT_UART, bt_rx + bt_rx_len, sizeof(bt_rx) - bt_rx_len);
	if (n)
	{
		bt_rx_len += n;
		_bt_hci_parse();
	}

	if (!bt_hci_info.ready)
		_bt_init_run();

	for (u32 i = 0; i < ARRAY_SIZE(bt_hci_conns); i++)
	{
		bt_hci_conn_t *conn = &bt_hci_conns[i];
		if (!conn->active || conn->closing || !jc_is_attached(conn->type))
			continue;

		u8 params[3] = { conn->handle & 0xFF, conn->handle >> 8, 0x13 }; // Remote user terminated.
		_bt_hci_send_cmd(HCI_OP_DISCONNECT, params, 3);
		conn->closing = true;
	}
}

void bt_hci_stop()
{
	if (!bt_running)
		return;

	// End links cleanly.
	bool pending = false;
	for (u32 i = 0; i < ARRAY_SIZE(bt_hci_conns); i++)
	{
		bt_hci_conn_t *conn = &bt_hci_conns[i];
		if (!conn->active)
			continue;

		u8 params[3] = { conn->handle & 0xFF, conn->handle >> 8, 0x15 }; // Power off.
		_bt_hci_send_cmd(HCI_OP_DISCONNECT, params, 3);
		pending = true;
	}

	u32 end = get_tmr_ms() + 200;
	while (pending && get_tmr_ms() < end)
	{
		bt_hci_poll();

		pending = false;
		for (u32 i = 0; i < ARRAY_SIZE(bt_hci_conns); i++)
			pending |= bt_hci_conns[i].active;
	}

	bt_running = false;
	bt_hci_info.running = false;
	bt_hci_info.ready = false;
	_bt_patch_free();
	gpio_write(GPIO_PORT_H, GPIO_PIN_4, GPIO_LOW);
	clock_disable_uart(BT_UART);
}
