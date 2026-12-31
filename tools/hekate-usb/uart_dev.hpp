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

#pragma once

#include "scsi.hpp"

#include <cstdint>
#include <string>

// / hekate control commands over a serial port wired to the right Joy-Con rail
class UartDevice : public ScsiTransport
{
public:
	~UartDevice() override;

	bool open(const std::string &path) override;
	void close() override;
	bool isOpen() const override { return fd_ >= 0; }
	bool isControl() const override { return true; }
	const std::string &path() const override { return path_; }
	bool command(std::span<const uint8_t> cdb, ScsiDir dir, std::span<uint8_t> data, unsigned timeoutMs) override;
	bool read(uint64_t lba, std::span<uint8_t> buf) override;
	bool write(uint64_t lba, std::span<const uint8_t> buf) override;

private:
	bool writeAll(const uint8_t *buf, size_t len);
	bool readAll(uint8_t *buf, size_t len, unsigned timeoutMs);
	void drain();

	int fd_ = -1;
	std::string path_;
	uint32_t tag_ = 1;
};
