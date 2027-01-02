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

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "scsi.hpp"

enum class HekateAction : uint8_t { End = 1, Reboot, RebootRcm, PowerOff, Launch, LaunchMoreCfg, Ums, RebootOfw, Reload };

enum class HekateUms : uint8_t { Sd = 0, EmmcBoot0, EmmcBoot1, EmmcGpp, EmummcBoot0, EmummcBoot1, EmummcGpp };

constexpr uint32_t kHekateLunNone = 0xFFFFFFFF;

struct HekateInfo
{
	char     magic[4];
	uint32_t proto;
	uint32_t nyxVer;
	uint32_t soc;
	uint32_t lunType;
	uint32_t lunPartition;
	uint32_t lunSectors;
	uint32_t lunRo;
	uint32_t sdSectors;
	uint32_t emmcSectors;
	uint32_t emmcSerial;

	std::string lunName() const;
	std::string nyxVersion() const;
};

struct HekateEntry
{
	bool        moreCfg;
	int         index;
	std::string name;
};

using HekateProgress = std::function<bool(const std::string &stage, uint64_t done, uint64_t total)>;

class HekateDevice
{
public:
	static bool present();
	static bool presentUms();
	bool open(const std::string &path = {});
	bool openUart(const std::string &tty);
	void close() { if (dev_) dev_->close(); dev_.reset(); }
	bool isOpen() const { return dev_ && dev_->isOpen(); }
	const std::string &path() const { return dev_ ? dev_->path() : empty_; }
	const HekateInfo &info() const { return info_; }
	bool controlOnly() const { return info_.lunType == kHekateLunNone; }
	bool refresh();
	std::string lastError() const { return error_.empty() && dev_ ? dev_->lastError() : error_; }

	bool setText(const std::string &text);
	bool control(HekateAction action, uint8_t arg = 0);
	bool startUms(HekateUms disk, bool readOnly);
	bool entries(std::vector<HekateEntry> &out);
	bool charger(std::string &out, unsigned limitIdx = 0);
	bool typec(std::string &out);
	bool hash(uint32_t lba, uint32_t sectors, std::array<uint8_t, 32> &out);
	bool screenshot(std::vector<uint8_t> &xrgb);
	bool touch(uint16_t x, uint16_t y, bool down);
	bool pad(uint32_t buttons);
	bool setTime(uint32_t localEpoch);
	bool push(const std::string &local, const std::string &remote, const HekateProgress &progress);
	bool pull(const std::string &remote, const std::string &local, const HekateProgress &progress);
	static bool saveBmp(const std::string &path, const std::vector<uint8_t> &xrgb);
	static constexpr unsigned kScreenW = 1280, kScreenH = 720;

	bool backup(const std::string &base, uint64_t lba, uint64_t sectors, bool split, bool verify, const HekateProgress &progress);
	bool restore(const std::vector<std::string> &files, uint64_t lba, bool verify, const HekateProgress &progress);

private:
	bool readInfo();
	bool needDisk();
	bool verifyFile(const std::string &name, uint64_t lba, uint64_t bytes, const HekateProgress &progress);
	bool fileCommand(uint8_t op, ScsiDir dir, std::span<uint8_t> data, unsigned timeoutMs = 10000, uint32_t arg = 0);
	bool sendPath(uint8_t op, const std::string &path, uint32_t arg = 0);

	std::unique_ptr<ScsiTransport> dev_;
	HekateInfo  info_{};
	std::string error_;
	std::string empty_;
};
