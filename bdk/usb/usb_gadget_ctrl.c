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
#include <memory_map.h>
#include <mem/heap.h>
#include <soc/uart.h>
#include <soc/timer.h>

#define CTRL_CBW_SIG      0x43425355
#define CTRL_CSW_SIG      0x53425355
#define CTRL_CBW_LEN      31
#define CTRL_CSW_LEN      13
#define CTRL_MAX_DATA     SZ_1M
#define CTRL_POLL_ROUNDS  8
#define CTRL_POLL_FOLLOW_US 2000
#define CTRL_STATUS_PASS  0
#define CTRL_STATUS_FAIL  1

typedef struct _ctrl_cbw_t {
	u32 signature;
	u32 tag;
	u32 length;
	u8  flags;
	u8  lun;
	u8  cb_len;
	u8  cb[16];
} ctrl_cbw_t;

typedef struct _ctrl_csw_t {
	u32 signature;
	u32 tag;
	u32 residue;
	u8  status;
} ctrl_csw_t;

enum ctrl_state {
	CTRL_STATE_OFF = 0,
	CTRL_STATE_ENUM,
	CTRL_STATE_CBW
};

static usb_ops_t ctrl_ops;
static u32 ctrl_state = CTRL_STATE_OFF;
static u8 *ctrl_in_buf  = (u8 *)USB_EP_BULK_IN_BUF_ADDR;
static u8 *ctrl_out_buf = (u8 *)USB_EP_BULK_OUT_BUF_ADDR;

typedef struct _ctrl_io_t {
	int  (*read)(u8 *buf, u32 len, u32 *got);
	int  (*write)(const u8 *buf, u32 len, bool csw);
	void (*stall)(bool to_host);
} ctrl_io_t;

static int _usb_io_read(u8 *buf, u32 len, u32 *got)
{
	return ctrl_ops.usb_device_ep1_out_read(buf, len, got, USB_XFER_SYNCED_DATA);
}

static int _usb_io_write(const u8 *buf, u32 len, bool csw)
{
	u32 sent = 0;
	int res = ctrl_ops.usb_device_ep1_in_write((u8 *)buf, len, &sent, csw ? USB_XFER_SYNCED_CMD : USB_XFER_SYNCED_DATA);

	return res ? res : (sent != len ? -1 : 0);
}

static void _usb_io_stall(bool to_host)
{
	ctrl_ops.usbd_set_ep_stall(to_host ? USB_EP_BULK_IN : USB_EP_BULK_OUT, USB_EP_CFG_STALL);
}

static const ctrl_io_t usb_io = { _usb_io_read, _usb_io_write, _usb_io_stall };
static const ctrl_io_t *ctrl_io = &usb_io;

static void _ctrl_status(usb_ctxt_t *usbs, bool connected)
{
	if (usbs->set_text)
		usbs->set_text(usbs->label, connected ? "connected" : "");
}

bool usb_device_gadget_ctrl_supported()
{
	return true;
}

static int _ctrl_bring_up(usb_ctxt_t *usbs)
{
	if (ctrl_ops.usb_device_init())
	{
		ctrl_ops.usbd_end(false, true);
		ctrl_state = CTRL_STATE_OFF;
		_ctrl_status(usbs, false);
		return 1;
	}

	ctrl_ops.usb_device_enumerate_start(USB_GADGET_HEKATE_CTRL);
	ctrl_state = CTRL_STATE_ENUM;
	_ctrl_status(usbs, false);

	return 0;
}

static void _ctrl_restart(usb_ctxt_t *usbs, int code)
{
	_ctrl_status(usbs, false);
	ctrl_ops.usbd_end(true, false);
	_ctrl_bring_up(usbs);
}

static void _ctrl_queue_cbw()
{
	ctrl_ops.usb_device_ep1_out_read(ctrl_out_buf, CTRL_CBW_LEN, NULL, USB_XFER_START);
	ctrl_state = CTRL_STATE_CBW;
}

static int _ctrl_send(u8 *buf, u32 len)
{
	return ctrl_io->write(buf, len, false);
}

static int _ctrl_send_csw(u32 tag, u32 residue, u8 status)
{
	ctrl_csw_t *csw = (ctrl_csw_t *)ctrl_in_buf;

	csw->signature = CTRL_CSW_SIG;
	csw->tag       = tag;
	csw->residue   = residue;
	csw->status    = status;

	return ctrl_io->write(ctrl_in_buf, CTRL_CSW_LEN, true);
}

// Takes the data stage of a host to device command into ctrl_out_buf
static bool _ctrl_recv(u32 len)
{
	u32 got = 0;

	return !ctrl_io->read(ctrl_out_buf, len, &got) && got == len;
}

// SD file commands, reads fill ctrl_in_buf and set size, consumed is set once the host data is taken
static bool _ctrl_file(ctrl_cbw_t *cbw, bool to_host, u32 len, u32 *size, bool *consumed)
{
	switch (cbw->cb[1])
	{
	case HEKATE_FILE_OPEN_WRITE:
	case HEKATE_FILE_OPEN_READ:
	case HEKATE_FILE_MKDIR:
		if (to_host || !len || len > HEKATE_USB_PATH_MAX || !_ctrl_recv(len))
			return false;
		*consumed = true;
		ctrl_out_buf[len] = 0;
		if (cbw->cb[1] == HEKATE_FILE_MKDIR)
			return !usb_hekate_mkdir((char *)ctrl_out_buf);
		return !usb_hekate_file_open((char *)ctrl_out_buf, cbw->cb[1] == HEKATE_FILE_OPEN_WRITE,
			(cbw->cb[2] << 24) | (cbw->cb[3] << 16) | (cbw->cb[4] << 8) | cbw->cb[5]);

	case HEKATE_FILE_WRITE:
		if (to_host || !len || len > CTRL_MAX_DATA || !_ctrl_recv(len))
			return false;
		*consumed = true;
		return !usb_hekate_file_write(ctrl_out_buf, len);

	case HEKATE_FILE_READ:
		if (!to_host || len > CTRL_MAX_DATA)
			return false;
		return !usb_hekate_file_read(ctrl_in_buf, len, size);

	case HEKATE_FILE_SIZE:
	{
		if (!to_host || len < sizeof(u64))
			return false;
		u64 fsize = usb_hekate_file_size();
		memcpy(ctrl_in_buf, &fsize, sizeof(u64));
		*size = sizeof(u64);
		return true;
	}

	case HEKATE_FILE_CLOSE:
		if (len)
			return false;
		usb_hekate_file_close();
		return true;
	}

	return false;
}

static bool _ctrl_handle_cbw(usb_ctxt_t *usbs, ctrl_cbw_t *cbw)
{
	bool to_host = cbw->flags & 0x80;
	u32  len     = cbw->length;
	u32  size    = 0;
	u8   status  = CTRL_STATUS_PASS;
	bool action  = false;
	int  res;


	switch (cbw->cb[0])
	{
	case SC_HEKATE_INFO:
		if (!to_host || len > CTRL_MAX_DATA)
			goto unsupported;
		usb_hekate_info_fill((usb_hekate_info_t *)ctrl_in_buf, HEKATE_USB_LUN_NONE, 0, 0, 0);
		size = MIN(len, sizeof(usb_hekate_info_t));
		break;

	case SC_HEKATE_ENTRIES:
		if (!to_host || len > CTRL_MAX_DATA)
			goto unsupported;
		size = MIN(len, strlen(usb_hekate_boot_entries()));
		memcpy(ctrl_in_buf, usb_hekate_boot_entries(), size);
		break;

	case SC_HEKATE_CHARGER:
		if (!to_host || len > CTRL_MAX_DATA)
			goto unsupported;
		usb_hekate_charger_text(cbw->cb[1]);
		size = MIN(len, strlen(usb_hekate_charger_text(0)));
		memcpy(ctrl_in_buf, usb_hekate_charger_text(0), size);
		break;

	case SC_HEKATE_TYPEC:
		if (!to_host || len > CTRL_MAX_DATA)
			goto unsupported;
		size = MIN(len, strlen(usb_hekate_typec_text()));
		memcpy(ctrl_in_buf, usb_hekate_typec_text(), size);
		break;

	case SC_HEKATE_SCREEN:
		if (!to_host || len > HEKATE_USB_SCREEN_SZ)
			goto unsupported;
		size = usb_hekate_screen_copy(ctrl_in_buf, (cbw->cb[2] << 24) | (cbw->cb[3] << 16) | (cbw->cb[4] << 8) | cbw->cb[5], len);
		if (!size)
			goto unsupported;
		break;

	case SC_HEKATE_TOUCH:
		if (len)
			goto unsupported;
		usb_hekate_set_touch((cbw->cb[2] << 8) | cbw->cb[3], (cbw->cb[4] << 8) | cbw->cb[5], cbw->cb[1]);
		break;

	case SC_HEKATE_PAD:
		if (len)
			goto unsupported;
		usb_hekate_set_pad((cbw->cb[2] << 24) | (cbw->cb[3] << 16) | (cbw->cb[4] << 8) | cbw->cb[5]);
		break;

	case SC_HEKATE_TIME:
		if (len)
			goto unsupported;
		usb_hekate_set_time((cbw->cb[2] << 24) | (cbw->cb[3] << 16) | (cbw->cb[4] << 8) | cbw->cb[5]);
		break;

	case SC_HEKATE_FILE:
	{
		bool consumed = false;
		if (_ctrl_file(cbw, to_host, len, &size, &consumed))
			break;
		if (!consumed)
			goto unsupported;
		status = CTRL_STATUS_FAIL;
		len = 0;
		break;
	}

	case SC_HEKATE_TEXT:
		if (to_host || len > HEKATE_USB_TEXT_MAX)
			goto unsupported;
		if (len)
		{
			u32 got = 0;
			res = ctrl_io->read(ctrl_out_buf, len, &got);
			if (res || got != len)
				return false;
			ctrl_out_buf[len] = 0;
			if (usbs->set_text)
				usbs->set_text(usbs->label, (char *)ctrl_out_buf);
		}
		break;

	case SC_HEKATE_CTRL:
	{
		u32 act = cbw->cb[2];
		u32 arg = cbw->cb[3];
		if (len || act == UMS_ACTION_END || !usb_hekate_action_valid(act, arg))
			goto unsupported;
		usbs->action     = act;
		usbs->action_arg = arg;
		action = true;
		break;
	}

	default:
unsupported:
		status = CTRL_STATUS_FAIL;
		if (len)
			ctrl_io->stall(to_host);
		len = 0;
		break;
	}

	if (status == CTRL_STATUS_PASS && to_host && size < len)
	{
		memset(ctrl_in_buf + size, 0, len - size);
		size = len;
	}

	if (size && _ctrl_send(ctrl_in_buf, size))
		return false;

	if (_ctrl_send_csw(cbw->tag, len - size, status))
		return false;

	if (ctrl_io == &usb_io)
		_ctrl_status(usbs, true);

	return action;
}

int usb_device_gadget_ctrl_start(usb_ctxt_t *usbs)
{
	if (!usb_device_gadget_ctrl_supported())
		return 1;

	xusb_device_get_ops(&ctrl_ops);

	usbs->action     = UMS_ACTION_NONE;
	usbs->action_arg = 0;

	return _ctrl_bring_up(usbs);
}

bool usb_device_gadget_ctrl_poll(usb_ctxt_t *usbs)
{
	int res;

	if (ctrl_state == CTRL_STATE_OFF)
		return false;

	res = ctrl_ops.usb_device_poll(1);
	for (u32 i = 0; res == USB_RES_OK && i < CTRL_POLL_ROUNDS; i++)
		res = ctrl_ops.usb_device_poll(CTRL_POLL_FOLLOW_US);
	if (res != USB_RES_OK && res != USB_ERROR_TIMEOUT)
	{
		_ctrl_restart(usbs, res);
		return false;
	}

	if (ctrl_ops.usbd_handle_ep0_ctrl_setup(NULL) == USB_RES_BULK_RESET)
	{
		_ctrl_restart(usbs, USB_RES_BULK_RESET);
		return false;
	}

	switch (ctrl_state)
	{
	case CTRL_STATE_ENUM:
		if (ctrl_ops.usb_device_get_configured())
		{
			_ctrl_queue_cbw();
			_ctrl_status(usbs, true);
		}
		break;

	case CTRL_STATE_CBW:
		if (!ctrl_ops.usb_device_get_port_connected() || !ctrl_ops.usb_device_get_configured())
		{
			_ctrl_restart(usbs, 0);
			break;
		}

		u32 got = 0;
		res = ctrl_ops.usb_device_ep1_out_reading_finish(&got, 1);
		if (res == USB_ERROR_TIMEOUT)
			break;
		if (res)
		{
			_ctrl_restart(usbs, res);
			break;
		}

		ctrl_cbw_t cbw;
		memcpy(&cbw, ctrl_out_buf, CTRL_CBW_LEN);
		bool action = false;
		if (got == CTRL_CBW_LEN && cbw.signature == CTRL_CBW_SIG)
			action = _ctrl_handle_cbw(usbs, &cbw);

		if (ctrl_ops.usb_device_get_configured())
			_ctrl_queue_cbw();
		else
			_ctrl_restart(usbs, 1);

		return action;
	}

	return false;
}

bool usb_device_gadget_ctrl_connected()
{
	return ctrl_state == CTRL_STATE_CBW && ctrl_ops.usb_device_get_configured();
}

void usb_device_gadget_ctrl_end()
{
	if (ctrl_state == CTRL_STATE_OFF)
		return;

	ctrl_ops.usbd_end(true, false);
	ctrl_state = CTRL_STATE_OFF;
}

static u32  uart_ctrl_port;
static bool uart_ctrl_on;
static u8  *uart_in_buf;
static u8  *uart_out_buf;

static int _uart_io_read(u8 *buf, u32 len, u32 *got)
{
	u32 total = 0;
	u32 idle  = 0;

	while (total < len && idle < 4000)
	{
		u32 n = uart_recv(uart_ctrl_port, buf + total, len - total);
		if (n)
		{
			total += n;
			idle   = 0;
		}
		else
			idle++;
	}

	if (got)
		*got = total;

	return total == len ? 0 : -1;
}

static int _uart_io_write(const u8 *buf, u32 len, bool csw)
{
	while (len)
	{
		u32 n = MIN(len, 64);
		uart_send(uart_ctrl_port, buf, n);
		uart_wait_xfer(uart_ctrl_port, UART_TX_IDLE);
		msleep(1);
		buf += n;
		len -= n;
	}

	return 0;
}

static void _uart_io_stall(bool to_host)
{
}

static const ctrl_io_t uart_io = { _uart_io_read, _uart_io_write, _uart_io_stall };

void usb_device_gadget_ctrl_uart_start(u32 port)
{
	if (!uart_in_buf)
		uart_in_buf = malloc(CTRL_MAX_DATA + 1);
	if (!uart_out_buf)
		uart_out_buf = malloc(CTRL_MAX_DATA + 1);

	uart_ctrl_port = port;
	uart_empty_fifo(port, UART_IIR_FCR_RX_CLR);
	uart_ctrl_on = true;
}

void usb_device_gadget_ctrl_uart_end()
{
	uart_ctrl_on = false;
}

bool usb_device_gadget_ctrl_uart_poll(usb_ctxt_t *usbs)
{
	if (!uart_ctrl_on || !uart_rx_ready(uart_ctrl_port))
		return false;

	u8 *usb_in  = ctrl_in_buf;
	u8 *usb_out = ctrl_out_buf;
	ctrl_in_buf  = uart_in_buf;
	ctrl_out_buf = uart_out_buf;
	ctrl_io = &uart_io;

	bool action = false;
	u32  got    = 0;
	ctrl_cbw_t cbw;

	_uart_io_read(ctrl_out_buf, CTRL_CBW_LEN, &got);
	memcpy(&cbw, ctrl_out_buf, CTRL_CBW_LEN);
	if (got == CTRL_CBW_LEN && cbw.signature == CTRL_CBW_SIG)
		action = _ctrl_handle_cbw(usbs, &cbw);
	else
		uart_empty_fifo(uart_ctrl_port, UART_IIR_FCR_RX_CLR);

	ctrl_io = &usb_io;
	ctrl_in_buf  = usb_in;
	ctrl_out_buf = usb_out;

	return action;
}

u32 usb_device_gadget_ctrl_uart_state()
{
	return uart_ctrl_on ? (1 | (uart_rx_ready(uart_ctrl_port) ? 2 : 0)) : 0;
}

static u32 ctrl_debug;

void usb_device_gadget_ctrl_set_debug(u32 flags)
{
	ctrl_debug = flags;
}

u32 usb_device_gadget_ctrl_get_debug()
{
	return ctrl_debug;
}
