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

#include "uart_dev.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>

#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

namespace {

constexpr uint32_t kCbwSig = 0x43425355;
constexpr uint32_t kCswSig = 0x53425355;
constexpr unsigned kBaud = 115200;

struct __attribute__((packed)) Cbw
{
	uint32_t sig;
	uint32_t tag;
	uint32_t len;
	uint8_t  flags;
	uint8_t  lun;
	uint8_t  cbLen;
	uint8_t  cb[16];
};

struct __attribute__((packed)) Csw
{
	uint32_t sig;
	uint32_t tag;
	uint32_t residue;
	uint8_t  status;
};

unsigned transferMs(size_t bytes)
{
	return (unsigned)(bytes * 10 * 1000 / kBaud) + 2000;
}

} // namespace

UartDevice::~UartDevice()
{
	close();
}

bool UartDevice::open(const std::string &path)
{
	close();
	fd_ = ::open(path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
	if (fd_ < 0)
	{
		error_ = path + ": " + std::strerror(errno);
		return false;
	}

	termios tio{};
	if (tcgetattr(fd_, &tio) != 0)
	{
		error_ = path + ": tcgetattr: " + std::strerror(errno);
		close();
		return false;
	}
	cfmakeraw(&tio);
	tio.c_cflag |= CLOCAL | CREAD;
	tio.c_cflag &= ~(CRTSCTS | CSTOPB | PARENB | HUPCL);
	tio.c_cc[VMIN]  = 0;
	tio.c_cc[VTIME] = 0;
	cfsetispeed(&tio, B115200);
	cfsetospeed(&tio, B115200);
	if (tcsetattr(fd_, TCSANOW, &tio) != 0)
	{
		error_ = path + ": tcsetattr: " + std::strerror(errno);
		close();
		return false;
	}

	path_ = path;
	drain();
	return true;
}

void UartDevice::close()
{
	if (fd_ >= 0)
		::close(fd_);
	fd_ = -1;
}

void UartDevice::drain()
{
	tcflush(fd_, TCIOFLUSH);
	uint8_t junk[256];
	while (::read(fd_, junk, sizeof(junk)) > 0)
		;
}

bool UartDevice::writeAll(const uint8_t *buf, size_t len)
{
	size_t off = 0;
	while (off < len)
	{
		pollfd pfd{ fd_, POLLOUT, 0 };
		if (poll(&pfd, 1, 5000) <= 0)
		{
			error_ = "serial write timed out";
			return false;
		}
		ssize_t n = ::write(fd_, buf + off, len - off);
		if (n < 0)
		{
			if (errno == EAGAIN || errno == EINTR)
				continue;
			error_ = std::string("serial write: ") + std::strerror(errno);
			return false;
		}
		off += (size_t)n;
	}
	return tcdrain(fd_) == 0;
}

bool UartDevice::readAll(uint8_t *buf, size_t len, unsigned timeoutMs)
{
	using clock = std::chrono::steady_clock;
	auto deadline = clock::now() + std::chrono::milliseconds(timeoutMs);
	size_t off = 0;
	while (off < len)
	{
		auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - clock::now()).count();
		if (left <= 0)
		{
			error_ = "serial read timed out after " + std::to_string(off) + " of " + std::to_string(len) + " bytes";
			return false;
		}
		pollfd pfd{ fd_, POLLIN, 0 };
		int r = poll(&pfd, 1, (int)std::min<long long>(left, 1000));
		if (r < 0 && errno != EINTR)
		{
			error_ = std::string("serial poll: ") + std::strerror(errno);
			return false;
		}
		if (r <= 0)
			continue;
		ssize_t n = ::read(fd_, buf + off, len - off);
		if (n < 0)
		{
			if (errno == EAGAIN || errno == EINTR)
				continue;
			error_ = std::string("serial read: ") + std::strerror(errno);
			return false;
		}
		off += (size_t)n;
	}
	return true;
}

bool UartDevice::command(std::span<const uint8_t> cdb, ScsiDir dir, std::span<uint8_t> data, unsigned timeoutMs)
{
	if (fd_ < 0 || cdb.size() > 16)
		return false;

	Cbw cbw{};
	cbw.sig   = kCbwSig;
	cbw.tag   = tag_++;
	cbw.len   = (uint32_t)data.size();
	cbw.flags = dir == ScsiDir::ToHost ? 0x80 : 0x00;
	cbw.cbLen = (uint8_t)cdb.size();
	std::memcpy(cbw.cb, cdb.data(), cdb.size());

	drain();
	if (!writeAll((const uint8_t *)&cbw, sizeof(cbw)))
		return false;

	unsigned budget = std::max(timeoutMs, transferMs(data.size()));
	if (!data.empty())
	{
		if (dir == ScsiDir::ToHost)
		{
			if (!readAll(data.data(), data.size(), budget))
				return false;
		}
		else if (!writeAll(data.data(), data.size()))
			return false;
	}

	Csw csw{};
	if (!readAll((uint8_t *)&csw, sizeof(csw), budget))
		return false;
	if (csw.sig != kCswSig || csw.tag != cbw.tag)
	{
		error_ = "bad status block from the console";
		drain();
		return false;
	}
	if (csw.status != 0)
	{
		error_ = "command rejected by the console";
		return false;
	}
	return true;
}

bool UartDevice::read(uint64_t, std::span<uint8_t>)
{
	error_ = "block access is not available over the serial link";
	return false;
}

bool UartDevice::write(uint64_t, std::span<const uint8_t>)
{
	error_ = "block access is not available over the serial link";
	return false;
}
