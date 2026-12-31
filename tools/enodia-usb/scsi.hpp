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

#include <cstdint>
#include <span>
#include <string>
#include <vector>

enum class ScsiDir { None, ToHost, FromHost };

class ScsiTransport
{
public:
	virtual ~ScsiTransport() = default;

	virtual bool open(const std::string &path) = 0;
	virtual void close() = 0;
	virtual bool isOpen() const = 0;
	virtual bool isControl() const { return false; }
	virtual const std::string &path() const = 0;
	std::string lastError() const { return error_; }

	virtual bool command(std::span<const uint8_t> cdb, ScsiDir dir, std::span<uint8_t> data, unsigned timeoutMs = 10000) = 0;
	virtual bool read(uint64_t lba, std::span<uint8_t> buf) = 0;
	virtual bool write(uint64_t lba, std::span<const uint8_t> buf) = 0;

protected:
	std::string error_;
};

class SgDevice : public ScsiTransport
{
public:
	~SgDevice() override;
	bool open(const std::string &path) override;
	void close() override;
	bool isOpen() const override { return fd_ >= 0; }
	const std::string &path() const override { return path_; }
	bool command(std::span<const uint8_t> cdb, ScsiDir dir, std::span<uint8_t> data, unsigned timeoutMs) override;
	bool read(uint64_t lba, std::span<uint8_t> buf) override;
	bool write(uint64_t lba, std::span<const uint8_t> buf) override;

	static std::vector<std::string> candidates();

private:
	int fd_ = -1;
	std::string path_;
};
