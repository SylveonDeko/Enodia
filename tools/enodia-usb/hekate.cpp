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

#include "hekate.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <future>

#include "sha256.hpp"
#include "usb_bot.hpp"
#include "uart_dev.hpp"

namespace {

constexpr uint8_t SC_HEKATE_INFO = 0xC0;
constexpr uint8_t SC_HEKATE_TEXT = 0xC1;
constexpr uint8_t SC_HEKATE_CTRL = 0xC2;
constexpr uint8_t SC_HEKATE_HASH = 0xC3;
constexpr uint8_t SC_HEKATE_ENTRIES = 0xC4;
constexpr uint8_t SC_HEKATE_SCREEN = 0xC5;
constexpr uint8_t SC_HEKATE_TOUCH = 0xC6;
constexpr uint8_t SC_HEKATE_PAD = 0xC7;
constexpr uint8_t SC_HEKATE_CHARGER = 0xC8;
constexpr uint8_t SC_HEKATE_TYPEC = 0xC9;
constexpr uint8_t SC_HEKATE_TIME = 0xCA;
constexpr uint8_t SC_HEKATE_FILE = 0xCB;

enum : uint8_t { FileOpenWrite = 1, FileWrite, FileOpenRead, FileRead, FileClose, FileMkdir, FileSize };

constexpr uint32_t kFileChunk = 512u << 10;

constexpr size_t   kChunk = 4u << 20;
constexpr uint64_t kSplit = 2ull << 30;

std::string partName(const std::string &base, unsigned idx, bool split)
{
	if (!split)
		return base;
	return base + "." + (idx < 10 ? "0" : "") + std::to_string(idx);
}

std::string fileName(const std::string &path)
{
	auto pos = path.find_last_of("/\\");
	return pos == std::string::npos ? path : path.substr(pos + 1);
}

}

std::string HekateInfo::lunName() const
{
	if (lunType == kHekateLunNone)
		return "none (control)";
	if (lunType == 0)
		return "SD";
	switch (lunPartition)
	{
	case 0: return "eMMC RAW";
	case 1: return "eMMC GPP";
	case 2: return "eMMC BOOT0";
	case 3: return "eMMC BOOT1";
	}
	return "eMMC";
}

std::string HekateInfo::nyxVersion() const
{
	return std::to_string(nyxVer >> 24) + "." + std::to_string((nyxVer >> 16) & 0xFF) + "." + std::to_string((nyxVer >> 8) & 0xFF);
}

bool HekateDevice::readInfo()
{
	uint8_t cdb[10] = { SC_HEKATE_INFO, 0, 0, 0, 0, 0, 0, 0, sizeof(HekateInfo), 0 };
	uint8_t buf[sizeof(HekateInfo)]{};
	if (!dev_->command(cdb, ScsiDir::ToHost, buf, 2000))
		return false;
	std::memcpy(&info_, buf, sizeof(info_));
	return std::memcmp(info_.magic, "HKUS", 4) == 0;
}

bool HekateDevice::present()
{
	return UsbBotDevice::present();
}

bool HekateDevice::presentUms()
{
	return UsbBotDevice::presentUms();
}

bool HekateDevice::open(const std::string &path)
{
	error_.clear();

	if (!path.empty())
	{
		dev_ = std::make_unique<SgDevice>();
		if (!dev_->open(path))
		{
			error_ = dev_->lastError();
			dev_.reset();
			return false;
		}
		if (!readInfo())
		{
			error_ = path + " is not an Enodia UMS device";
			close();
			return false;
		}
		return true;
	}

	dev_ = std::make_unique<UsbBotDevice>();
	if (dev_->open({}) && readInfo())
		return true;
	std::string usbError = dev_->lastError();
	close();

	for (const auto &cand : SgDevice::candidates())
	{
		dev_ = std::make_unique<SgDevice>();
		if (dev_->open(cand) && readInfo())
			return true;
		close();
	}
	error_ = "no Nyx UMS device found (" + usbError + ")";
	return false;
}

bool HekateDevice::refresh()
{
	error_.clear();
	return readInfo();
}

bool HekateDevice::setText(const std::string &text)
{
	error_.clear();
	std::vector<uint8_t> data(text.begin(), text.end());
	if (data.size() > 256)
		data.resize(256);
	uint8_t cdb[10] = { SC_HEKATE_TEXT, 0, 0, 0, 0, 0, 0, (uint8_t)(data.size() >> 8), (uint8_t)data.size(), 0 };
	return dev_->command(cdb, ScsiDir::FromHost, data, 2000);
}

bool HekateDevice::control(HekateAction action, uint8_t arg)
{
	error_.clear();
	uint8_t cdb[10] = { SC_HEKATE_CTRL, 0, (uint8_t)action, arg, 0, 0, 0, 0, 0, 0 };
	return dev_->command(cdb, ScsiDir::None, {}, 2000);
}

bool HekateDevice::startUms(HekateUms disk, bool readOnly)
{
	return control(HekateAction::Ums, (uint8_t)((uint8_t)disk | (readOnly ? 0x80 : 0)));
}

bool HekateDevice::entries(std::vector<HekateEntry> &out)
{
	error_.clear();
	out.clear();
	std::vector<uint8_t> buf(4096);
	uint8_t cdb[10] = { SC_HEKATE_ENTRIES, 0, 0, 0, 0, 0, 0, (uint8_t)(buf.size() >> 8), (uint8_t)buf.size(), 0 };
	if (!dev_->command(cdb, ScsiDir::ToHost, buf, 2000))
		return false;

	std::string text(buf.begin(), buf.end());
	text = text.substr(0, text.find('\0'));
	size_t pos = 0;
	while (pos < text.size())
	{
		size_t end = text.find('\n', pos);
		if (end == std::string::npos)
			end = text.size();
		std::string line = text.substr(pos, end - pos);
		pos = end + 1;
		size_t sp = line.find(' ');
		if (line.size() < 3 || sp == std::string::npos)
			continue;
		HekateEntry e;
		e.moreCfg = line[0] == 'I';
		e.index   = std::atoi(line.c_str() + 1);
		e.name    = line.substr(sp + 1);
		out.push_back(e);
	}
	return true;
}

bool HekateDevice::screenshot(std::vector<uint8_t> &xrgb)
{
	error_.clear();
	xrgb.resize((size_t)kScreenW * kScreenH * 4);
	for (size_t off = 0; off < xrgb.size();)
	{
		uint32_t len = (uint32_t)std::min<size_t>(512 * 1024, xrgb.size() - off);
		uint32_t o = (uint32_t)off;
		uint8_t cdb[10] = { SC_HEKATE_SCREEN, 0,
			(uint8_t)(o >> 24), (uint8_t)(o >> 16), (uint8_t)(o >> 8), (uint8_t)o,
			(uint8_t)(len >> 24), (uint8_t)(len >> 16), (uint8_t)(len >> 8), (uint8_t)len };
		if (!dev_->command(cdb, ScsiDir::ToHost, {xrgb.data() + off, len}, 10000))
			return false;
		off += len;
	}
	return true;
}

bool HekateDevice::touch(uint16_t x, uint16_t y, bool down)
{
	error_.clear();
	uint8_t cdb[10] = { SC_HEKATE_TOUCH, (uint8_t)down, (uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(y >> 8), (uint8_t)y, 0, 0, 0, 0 };
	return dev_->command(cdb, ScsiDir::None, {}, 2000);
}

bool HekateDevice::pad(uint32_t buttons)
{
	error_.clear();
	uint8_t cdb[10] = { SC_HEKATE_PAD, 0, (uint8_t)(buttons >> 24), (uint8_t)(buttons >> 16), (uint8_t)(buttons >> 8), (uint8_t)buttons, 0, 0, 0, 0 };
	return dev_->command(cdb, ScsiDir::None, {}, 2000);
}

bool HekateDevice::saveBmp(const std::string &path, const std::vector<uint8_t> &xrgb)
{
	std::ofstream f(path, std::ios::binary);
	if (!f)
		return false;
	uint32_t size = (uint32_t)xrgb.size();
	uint8_t hdr[54] = { 'B', 'M' };
	auto put32 = [&](size_t off, uint32_t v) { for (int i = 0; i < 4; i++) hdr[off + (size_t)i] = (uint8_t)(v >> (8 * i)); };
	put32(2, size + 54);
	put32(10, 54);
	put32(14, 40);
	put32(18, kScreenW);
	put32(22, kScreenH);
	hdr[26] = 1;
	hdr[28] = 32;
	put32(34, size);
	put32(38, 2834);
	put32(42, 2834);
	f.write((const char *)hdr, sizeof(hdr));
	size_t line = (size_t)kScreenW * 4;
	for (unsigned y = kScreenH; y-- > 0;)
		f.write((const char *)xrgb.data() + y * line, (std::streamsize)line);
	return f.good();
}

bool HekateDevice::hash(uint32_t lba, uint32_t sectors, std::array<uint8_t, 32> &out)
{
	error_.clear();
	if (!needDisk())
		return false;
	uint8_t cdb[12] = { SC_HEKATE_HASH, 0,
		(uint8_t)(lba >> 24), (uint8_t)(lba >> 16), (uint8_t)(lba >> 8), (uint8_t)lba,
		(uint8_t)(sectors >> 24), (uint8_t)(sectors >> 16), (uint8_t)(sectors >> 8), (uint8_t)sectors, 0, 0 };
	unsigned timeout = 30000 + (unsigned)((uint64_t)sectors * 512 / (50ull << 20)) * 1000;
	return dev_->command(cdb, ScsiDir::ToHost, out, timeout);
}

bool HekateDevice::needDisk()
{
	if (!controlOnly())
		return true;
	error_ = "Nyx is not in UMS, start UMS first";
	return false;
}

bool HekateDevice::backup(const std::string &base, uint64_t lba, uint64_t sectors, bool split, bool verify, const HekateProgress &progress)
{
	error_.clear();
	if (!needDisk())
		return false;
	if (!sectors)
		sectors = info_.lunSectors - lba;
	if (lba + sectors > info_.lunSectors)
	{
		error_ = "range exceeds the device";
		return false;
	}

	uint64_t total    = sectors * 512;
	uint64_t partSize = split ? kSplit : total;
	unsigned parts    = (unsigned)((total + partSize - 1) / partSize);
	std::vector<uint8_t> bufs[2] = { std::vector<uint8_t>(kChunk), std::vector<uint8_t>(kChunk) };
	uint64_t done = 0;

	for (unsigned p = 0; p < parts; p++)
	{
		std::string name = partName(base, p, split);
		std::ofstream f(name, std::ios::binary | std::ios::trunc);
		if (!f)
		{
			error_ = "cannot create " + name;
			return false;
		}

		Sha256 sha;
		uint64_t partStart = done;
		uint64_t partEnd   = std::min(total, partStart + partSize);
		unsigned slot = 0;
		bool sinkOk = true;
		std::future<void> sink;
		auto drain = [&] {
			if (sink.valid())
				sink.get();
		};
		while (done < partEnd)
		{
			size_t n = (size_t)std::min<uint64_t>(kChunk, partEnd - done);
			if (!dev_->read(lba + done / 512, {bufs[slot].data(), n}))
			{
				drain();
				error_ = "read at sector " + std::to_string(lba + done / 512) + ": " + dev_->lastError();
				return false;
			}
			drain();
			if (!sinkOk)
			{
				error_ = "cannot write " + name;
				return false;
			}
			sink = std::async(std::launch::async, [&, slot, n] {
				f.write((const char *)bufs[slot].data(), (std::streamsize)n);
				sinkOk = f.good();
				sha.update({bufs[slot].data(), n});
			});
			done += n;
			slot ^= 1;
			if (progress && !progress("Reading", done, total))
			{
				drain();
				error_ = "cancelled";
				return false;
			}
		}
		drain();
		if (!sinkOk)
		{
			error_ = "cannot write " + name;
			return false;
		}
		f.close();

		auto host = sha.finish();
		std::ofstream(name + ".sha256") << Sha256::hex(host) << "  " << fileName(name) << "\n";

		if (verify && !verifyFile(name, lba + partStart / 512, partEnd - partStart, progress))
			return false;
	}

	return true;
}

bool HekateDevice::verifyFile(const std::string &name, uint64_t lba, uint64_t bytes, const HekateProgress &progress)
{
	std::ifstream f(name, std::ios::binary);
	if (!f)
	{
		error_ = "cannot open " + name;
		return false;
	}

	std::vector<uint8_t> dev(kChunk), file[2] = { std::vector<uint8_t>(kChunk), std::vector<uint8_t>(kChunk) };
	unsigned slot = 0;
	auto load = [&](unsigned s, size_t n) {
		f.read((char *)file[s].data(), (std::streamsize)n);
		return (size_t)f.gcount() == n;
	};
	uint64_t done = 0;
	size_t n = (size_t)std::min<uint64_t>(kChunk, bytes);
	std::future<bool> next = std::async(std::launch::async, load, slot, n);
	while (done < bytes)
	{
		if (!dev_->read(lba + done / 512, {dev.data(), n}))
		{
			next.get();
			error_ = "read at sector " + std::to_string(lba + done / 512) + ": " + dev_->lastError();
			return false;
		}
		bool loaded = next.get();
		size_t pending = (size_t)std::min<uint64_t>(kChunk, bytes - done - n);
		if (pending)
			next = std::async(std::launch::async, load, slot ^ 1, pending);
		if (!loaded || std::memcmp(dev.data(), file[slot].data(), n))
		{
			if (pending)
				next.get();
			error_ = fileName(name) + " does not match the device at sector " + std::to_string(lba + done / 512);
			return false;
		}
		done += n;
		n = pending;
		slot ^= 1;
		if (progress && !progress("Verifying " + fileName(name), done, bytes))
		{
			if (pending)
				next.get();
			error_ = "cancelled";
			return false;
		}
	}
	return true;
}

bool HekateDevice::restore(const std::vector<std::string> &files, uint64_t lba, bool verify, const HekateProgress &progress)
{
	error_.clear();
	if (!needDisk())
		return false;
	if (info_.lunRo)
	{
		error_ = "device is read only, start UMS in read write mode";
		return false;
	}

	uint64_t total = 0;
	for (const auto &name : files)
	{
		std::ifstream f(name, std::ios::binary | std::ios::ate);
		if (!f)
		{
			error_ = "cannot open " + name;
			return false;
		}
		total += (uint64_t)f.tellg();
	}
	if ((total & 511) || lba + total / 512 > info_.lunSectors)
	{
		error_ = "image does not fit the device or is not sector aligned";
		return false;
	}

	std::vector<uint8_t> bufs[2] = { std::vector<uint8_t>(kChunk), std::vector<uint8_t>(kChunk) };
	uint64_t done = 0;

	for (const auto &name : files)
	{
		std::ifstream f(name, std::ios::binary);
		uint64_t partStart = done;
		unsigned slot = 0;
		auto load = [&](unsigned s) {
			f.read((char *)bufs[s].data(), (std::streamsize)kChunk);
			size_t n = (size_t)f.gcount();
			return n;
		};
		size_t n = load(slot);
		while (n)
		{
			std::future<size_t> next = std::async(std::launch::async, load, slot ^ 1);
			bool ok = dev_->write(lba + done / 512, {bufs[slot].data(), n});
			size_t pending = next.get();
			if (!ok)
			{
				error_ = "write at sector " + std::to_string(lba + done / 512) + ": " + dev_->lastError();
				return false;
			}
			done += n;
			n = pending;
			slot ^= 1;
			if (progress && !progress("Writing", done, total))
			{
				error_ = "cancelled";
				return false;
			}
		}

		if (verify && !verifyFile(name, lba + partStart / 512, done - partStart, progress))
			return false;
	}

	return true;
}

bool HekateDevice::charger(std::string &out, unsigned limitIdx)
{
	error_.clear();
	std::vector<uint8_t> buf(160);
	uint8_t cdb[10] = { SC_HEKATE_CHARGER, (uint8_t)limitIdx, 0, 0, 0, 0, 0, 0, (uint8_t)buf.size(), 0 };
	if (!dev_->command(cdb, ScsiDir::ToHost, buf, 2000))
		return false;
	out.assign(buf.begin(), buf.end());
	out = out.substr(0, out.find('\0'));
	return true;
}

bool HekateDevice::typec(std::string &out)
{
	error_.clear();
	std::vector<uint8_t> buf(1024);
	uint8_t cdb[10] = { SC_HEKATE_TYPEC, 0, 0, 0, 0, 0, 0, (uint8_t)(buf.size() >> 8), (uint8_t)buf.size(), 0 };
	if (!dev_->command(cdb, ScsiDir::ToHost, buf, 5000))
		return false;
	out.assign(buf.begin(), buf.end());
	out = out.substr(0, out.find('\0'));
	return true;
}

bool HekateDevice::openUart(const std::string &tty)
{
	error_.clear();
	dev_ = std::make_unique<UartDevice>();
	if (!dev_->open(tty))
	{
		error_ = dev_->lastError();
		dev_.reset();
		return false;
	}
	if (!readInfo())
	{
		error_ = "no Enodia answered on " + tty + ": " + dev_->lastError();
		close();
		return false;
	}
	return true;
}

bool HekateDevice::setTime(uint32_t localEpoch)
{
	error_.clear();
	uint8_t cdb[10] = { SC_HEKATE_TIME, 0, (uint8_t)(localEpoch >> 24), (uint8_t)(localEpoch >> 16), (uint8_t)(localEpoch >> 8), (uint8_t)localEpoch, 0, 0, 0, 0 };
	return dev_->command(cdb, ScsiDir::None, {}, 2000);
}

bool HekateDevice::fileCommand(uint8_t op, ScsiDir dir, std::span<uint8_t> data, unsigned timeoutMs, uint32_t arg)
{
	uint32_t len = (uint32_t)data.size();
	uint8_t cdb[10] = { SC_HEKATE_FILE, op, (uint8_t)(arg >> 24), (uint8_t)(arg >> 16), (uint8_t)(arg >> 8), (uint8_t)arg, (uint8_t)(len >> 24), (uint8_t)(len >> 16), (uint8_t)(len >> 8), (uint8_t)len };
	return dev_->command(cdb, dir, data, timeoutMs);
}

bool HekateDevice::sendPath(uint8_t op, const std::string &path, uint32_t arg)
{
	std::vector<uint8_t> data(path.begin(), path.end());
	return fileCommand(op, ScsiDir::FromHost, data, 30000, arg);
}

bool HekateDevice::push(const std::string &local, const std::string &remote, const HekateProgress &progress)
{
	error_.clear();
	if (info_.proto < 4 || !controlOnly())
	{
		error_ = "file transfer needs USB control mode on a newer Nyx";
		return false;
	}

	std::ifstream in(local, std::ios::binary);
	if (!in)
	{
		error_ = "cannot read " + local;
		return false;
	}
	in.seekg(0, std::ios::end);
	uint64_t total = (uint64_t)in.tellg();
	in.seekg(0);

	for (size_t slash = remote.find('/'); slash != std::string::npos; slash = remote.find('/', slash + 1))
		if (slash && !sendPath(FileMkdir, remote.substr(0, slash)))
		{
			error_ = "cannot create " + remote.substr(0, slash);
			return false;
		}

	if (total > 0xFFFFFFFFull)
	{
		error_ = local + " is over 4 GB";
		return false;
	}
	if (!sendPath(FileOpenWrite, remote, (uint32_t)total))
	{
		error_ = "cannot create " + remote;
		return false;
	}

	std::vector<uint8_t> buf(kFileChunk);
	uint64_t done = 0;
	bool ok = true;
	while (ok && done < total)
	{
		uint32_t len = (uint32_t)std::min<uint64_t>(buf.size(), total - done);
		in.read((char *)buf.data(), len);
		ok = in && fileCommand(FileWrite, ScsiDir::FromHost, {buf.data(), len}, 30000);
		done += len;
		if (ok && progress && !progress("push", done, total))
			ok = false;
	}

	bool closed = fileCommand(FileClose, ScsiDir::None, {}, 10000);
	if (ok && !closed)
		error_ = "cannot finish " + remote;
	else if (!ok && error_.empty())
		error_ = "write failed on " + remote;

	return ok && closed;
}

bool HekateDevice::pull(const std::string &remote, const std::string &local, const HekateProgress &progress)
{
	error_.clear();
	if (info_.proto < 4 || !controlOnly())
	{
		error_ = "file transfer needs USB control mode on a newer Nyx";
		return false;
	}

	if (!sendPath(FileOpenRead, remote))
	{
		error_ = "cannot open " + remote;
		return false;
	}

	uint8_t sizeBuf[8] = {};
	bool ok = fileCommand(FileSize, ScsiDir::ToHost, sizeBuf);
	uint64_t total = 0;
	for (int k = 7; k >= 0; k--)
		total = (total << 8) | sizeBuf[k];

	std::ofstream out;
	if (ok)
	{
		out.open(local, std::ios::binary | std::ios::trunc);
		if (!out)
		{
			error_ = "cannot write " + local;
			ok = false;
		}
	}

	std::vector<uint8_t> buf(kFileChunk);
	uint64_t done = 0;
	while (ok && done < total)
	{
		uint32_t len = (uint32_t)std::min<uint64_t>(buf.size(), total - done);
		ok = fileCommand(FileRead, ScsiDir::ToHost, {buf.data(), len}, 30000);
		if (ok)
		{
			out.write((const char *)buf.data(), len);
			ok = (bool)out;
		}
		done += len;
		if (ok && progress && !progress("pull", done, total))
			ok = false;
	}

	fileCommand(FileClose, ScsiDir::None, {}, 10000);
	if (!ok && error_.empty())
		error_ = "read failed on " + remote;

	return ok;
}
