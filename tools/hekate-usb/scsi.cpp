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

#include "scsi.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>

#ifdef __linux__
#include <fcntl.h>
#include <scsi/sg.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

SgDevice::~SgDevice()
{
	close();
}

bool SgDevice::open(const std::string &path)
{
#ifdef __linux__
	fd_ = ::open(path.c_str(), O_RDWR | O_LARGEFILE);
	if (fd_ < 0 && (errno == EROFS || errno == EACCES))
		fd_ = ::open(path.c_str(), O_RDONLY | O_LARGEFILE);
	if (fd_ < 0)
	{
		error_ = std::strerror(errno);
		return false;
	}
	path_ = path;
	uint8_t allow[6] = { 0x1E, 0, 0, 0, 0, 0 };
	command(allow, ScsiDir::None, {}, 1000);
	return true;
#else
	(void)path;
	error_ = "unsupported platform";
	return false;
#endif
}

void SgDevice::close()
{
#ifdef __linux__
	if (fd_ >= 0)
	{
		uint8_t allow[6] = { 0x1E, 0, 0, 0, 0, 0 };
		command(allow, ScsiDir::None, {}, 1000);
		::close(fd_);
	}
#endif
	fd_ = -1;
}

bool SgDevice::command(std::span<const uint8_t> cdb, ScsiDir dir, std::span<uint8_t> data, unsigned timeoutMs)
{
#ifdef __linux__
	sg_io_hdr_t io{};
	uint8_t sense[32]{};

	io.interface_id    = 'S';
	io.cmdp            = const_cast<uint8_t *>(cdb.data());
	io.cmd_len         = static_cast<unsigned char>(cdb.size());
	io.dxferp          = data.data();
	io.dxfer_len       = static_cast<unsigned>(data.size());
	io.dxfer_direction = dir == ScsiDir::ToHost ? SG_DXFER_FROM_DEV : dir == ScsiDir::FromHost ? SG_DXFER_TO_DEV : SG_DXFER_NONE;
	io.sbp             = sense;
	io.mx_sb_len       = sizeof(sense);
	io.timeout         = timeoutMs;

	if (ioctl(fd_, SG_IO, &io) < 0)
	{
		error_ = std::string("SG_IO: ") + std::strerror(errno);
		return false;
	}

	if (io.status || io.host_status || io.driver_status)
	{
		char buf[96];
		std::snprintf(buf, sizeof(buf), "status %02x host %02x driver %02x sense %02x/%02x/%02x",
			io.status, io.host_status, io.driver_status, sense[2] & 0x0F, sense[12], sense[13]);
		error_ = buf;
		return false;
	}

	return true;
#else
	(void)cdb; (void)dir; (void)data; (void)timeoutMs;
	return false;
#endif
}

bool SgDevice::read(uint64_t lba, std::span<uint8_t> buf)
{
#ifdef __linux__
	size_t done = 0;
	while (done < buf.size())
	{
		ssize_t n = pread(fd_, buf.data() + done, buf.size() - done, static_cast<off_t>(lba * 512 + done));
		if (n <= 0)
		{
			error_ = std::strerror(errno);
			return false;
		}
		done += static_cast<size_t>(n);
	}
	return true;
#else
	(void)lba; (void)buf;
	return false;
#endif
}

bool SgDevice::write(uint64_t lba, std::span<const uint8_t> buf)
{
#ifdef __linux__
	size_t done = 0;
	while (done < buf.size())
	{
		ssize_t n = pwrite(fd_, buf.data() + done, buf.size() - done, static_cast<off_t>(lba * 512 + done));
		if (n <= 0)
		{
			error_ = std::strerror(errno);
			return false;
		}
		done += static_cast<size_t>(n);
	}
	return true;
#else
	(void)lba; (void)buf;
	return false;
#endif
}

std::vector<std::string> SgDevice::candidates()
{
	std::vector<std::string> out;
#ifdef __linux__
	for (const auto &entry : std::filesystem::directory_iterator("/sys/block"))
	{
		std::string name = entry.path().filename();
		if (name.rfind("sd", 0) == 0 && std::filesystem::exists(entry.path() / "device"))
			out.push_back("/dev/" + name);
	}
#endif
	return out;
}
