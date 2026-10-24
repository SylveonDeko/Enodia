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

#include "usb_bot.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <libusb-1.0/libusb.h>

namespace {

constexpr uint16_t kVid     = 0x11EC;
constexpr uint16_t kPidUms  = 0xA7E0;
constexpr uint16_t kPidCtrl = 0xA7E3;
constexpr uint32_t kCbwSig = 0x43425355;
constexpr uint32_t kCswSig = 0x53425355;
constexpr size_t   kMaxIo  = 2u << 20;

#pragma pack(push, 1)
struct Cbw
{
	uint32_t sig;
	uint32_t tag;
	uint32_t len;
	uint8_t  flags;
	uint8_t  lun;
	uint8_t  cbLen;
	uint8_t  cb[16];
};

struct Csw
{
	uint32_t sig;
	uint32_t tag;
	uint32_t residue;
	uint8_t  status;
};
#pragma pack(pop)

static_assert(sizeof(Cbw) == 31);
static_assert(sizeof(Csw) == 13);


std::string mountedPartition(libusb_device *dev)
{
	namespace fs = std::filesystem;

	uint8_t ports[8];
	int n = libusb_get_port_numbers(dev, ports, sizeof(ports));
	if (n <= 0)
		return {};
	std::string name = std::to_string(libusb_get_bus_number(dev)) + "-";
	for (int i = 0; i < n; i++)
		name += (i ? "." : "") + std::to_string(ports[i]);

	std::error_code ec;
	std::vector<std::string> disks;
	fs::path intf = fs::path("/sys/bus/usb/devices") / (name + ":1.0");
	for (auto it = fs::recursive_directory_iterator(intf, fs::directory_options::skip_permission_denied, ec);
		 !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
	{
		if (it->path().filename() == "block" && it.depth() < 6)
		{
			for (const auto &blk : fs::directory_iterator(it->path(), ec))
				disks.push_back("/dev/" + blk.path().filename().string());
			it.disable_recursion_pending();
		}
	}

	std::ifstream mounts("/proc/mounts");
	std::string line;
	while (std::getline(mounts, line))
	{
		std::string src = line.substr(0, line.find(' '));
		for (const auto &disk : disks)
			if (src.rfind(disk, 0) == 0)
				return src;
	}
	return {};
}
} // namespace

UsbBotDevice::UsbBotDevice()
{
	libusb_init(&ctx_);
}

UsbBotDevice::~UsbBotDevice()
{
	close();
	if (ctx_)
		libusb_exit(ctx_);
}

bool UsbBotDevice::present()
{
	libusb_context *ctx = nullptr;
	if (libusb_init(&ctx) < 0)
		return false;
	libusb_device_handle *h = libusb_open_device_with_vid_pid(ctx, kVid, kPidUms);
	if (!h)
		h = libusb_open_device_with_vid_pid(ctx, kVid, kPidCtrl);
	bool found = h != nullptr;
	if (h)
		libusb_close(h);
	libusb_exit(ctx);
	return found;
}

bool UsbBotDevice::presentUms()
{
	libusb_context *ctx = nullptr;
	if (libusb_init(&ctx) < 0)
		return false;
	libusb_device_handle *h = libusb_open_device_with_vid_pid(ctx, kVid, kPidUms);
	bool found = h != nullptr;
	if (h)
		libusb_close(h);
	libusb_exit(ctx);
	return found;
}

bool UsbBotDevice::open(const std::string &)
{
	if (!ctx_)
	{
		error_ = "libusb init failed";
		return false;
	}

	control_ = false;
	handle_ = libusb_open_device_with_vid_pid(ctx_, kVid, kPidUms);
	if (!handle_)
	{
		handle_ = libusb_open_device_with_vid_pid(ctx_, kVid, kPidCtrl);
		control_ = handle_ != nullptr;
	}
	if (!handle_)
	{
		error_ = "no Nyx USB device, or no permission for it";
		return false;
	}

	if (!control_)
	{
		std::string busy = mountedPartition(libusb_get_device(handle_));
		if (!busy.empty())
		{
			error_ = busy + " is mounted, eject the disk first";
			libusb_close(handle_);
			handle_ = nullptr;
			return false;
		}
	}

	libusb_set_auto_detach_kernel_driver(handle_, 1);
	int r = libusb_claim_interface(handle_, 0);
	if (r < 0)
	{
		error_ = std::string("claim interface: ") + libusb_strerror(r);
		libusb_close(handle_);
		handle_ = nullptr;
		return false;
	}

	libusb_device *dev = libusb_get_device(handle_);
	path_ = "usb " + std::to_string(libusb_get_bus_number(dev)) + "-" + std::to_string(libusb_get_port_number(dev));

	if (!control_)
	{
		uint8_t maxLun = 0;
		libusb_control_transfer(handle_, 0xA1, 0xFE, 0, 0, &maxLun, 1, 1000);
		allowRemoval();
	}
	return true;
}

void UsbBotDevice::allowRemoval()
{
	uint8_t allow[6] = { 0x1E, 0, 0, 0, 0, 0 };
	command(allow, ScsiDir::None, {}, 1000);
}

void UsbBotDevice::close()
{
	if (!handle_)
		return;
	if (!control_)
		allowRemoval();
	libusb_release_interface(handle_, 0);
	libusb_close(handle_);
	handle_ = nullptr;
}

bool UsbBotDevice::bulk(uint8_t ep, uint8_t *data, int len, int &done, unsigned timeoutMs)
{
	int r = libusb_bulk_transfer(handle_, ep, data, len, &done, timeoutMs);
	if (r < 0)
	{
		error_ = std::string("bulk: ") + libusb_strerror(r);
		if (r == LIBUSB_ERROR_PIPE)
			libusb_clear_halt(handle_, ep);
		return false;
	}
	return true;
}

bool UsbBotDevice::reset()
{
	libusb_control_transfer(handle_, 0x21, 0xFF, 0, 0, nullptr, 0, 1000);
	libusb_clear_halt(handle_, epIn_);
	libusb_clear_halt(handle_, epOut_);
	return true;
}

bool UsbBotDevice::command(std::span<const uint8_t> cdb, ScsiDir dir, std::span<uint8_t> data, unsigned timeoutMs)
{
	if (!handle_ || cdb.size() > 16)
		return false;

	Cbw cbw{};
	cbw.sig   = kCbwSig;
	cbw.tag   = tag_++;
	cbw.len   = (uint32_t)data.size();
	cbw.flags = dir == ScsiDir::ToHost ? 0x80 : 0x00;
	cbw.cbLen = (uint8_t)cdb.size();
	std::memcpy(cbw.cb, cdb.data(), cdb.size());

	int done = 0;
	if (!bulk(epOut_, (uint8_t *)&cbw, sizeof(cbw), done, 2000))
		return false;

	if (!data.empty())
	{
		uint8_t ep = dir == ScsiDir::ToHost ? epIn_ : epOut_;
		size_t off = 0;
		while (off < data.size())
		{
			int n = (int)std::min(kMaxIo, data.size() - off);
			if (!bulk(ep, data.data() + off, n, done, timeoutMs))
			{
				reset();
				return false;
			}
			off += (size_t)done;
			if (done == 0)
				break;
		}
	}

	Csw csw{};
	if (!bulk(epIn_, (uint8_t *)&csw, sizeof(csw), done, timeoutMs))
	{
		if (!bulk(epIn_, (uint8_t *)&csw, sizeof(csw), done, timeoutMs))
		{
			reset();
			return false;
		}
	}
	if (done != (int)sizeof(csw) || csw.sig != kCswSig || csw.tag != cbw.tag)
	{
		error_ = "bad CSW";
		reset();
		return false;
	}
	if (csw.status)
	{
		error_ = csw.status == 1 ? "command failed" : "phase error";
		if (csw.status == 2)
			reset();
		return false;
	}
	return true;
}

bool UsbBotDevice::read(uint64_t lba, std::span<uint8_t> buf)
{
	size_t off = 0;
	while (off < buf.size())
	{
		size_t n = std::min(kMaxIo, buf.size() - off);
		uint32_t sectors = (uint32_t)(n / 512);
		uint32_t l = (uint32_t)(lba + off / 512);
		uint8_t cdb[10] = { 0x28, 0, (uint8_t)(l >> 24), (uint8_t)(l >> 16), (uint8_t)(l >> 8), (uint8_t)l, 0, (uint8_t)(sectors >> 8), (uint8_t)sectors, 0 };
		if (!command(cdb, ScsiDir::ToHost, {buf.data() + off, n}, 30000))
			return false;
		off += n;
	}
	return true;
}

bool UsbBotDevice::write(uint64_t lba, std::span<const uint8_t> buf)
{
	size_t off = 0;
	while (off < buf.size())
	{
		size_t n = std::min(kMaxIo, buf.size() - off);
		uint32_t sectors = (uint32_t)(n / 512);
		uint32_t l = (uint32_t)(lba + off / 512);
		uint8_t cdb[10] = { 0x2A, 0, (uint8_t)(l >> 24), (uint8_t)(l >> 16), (uint8_t)(l >> 8), (uint8_t)l, 0, (uint8_t)(sectors >> 8), (uint8_t)sectors, 0 };
		if (!command(cdb, ScsiDir::FromHost, {const_cast<uint8_t *>(buf.data()) + off, n}, 30000))
			return false;
		off += n;
	}
	return true;
}
