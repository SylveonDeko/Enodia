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

struct libusb_context;
struct libusb_device_handle;

class UsbBotDevice : public ScsiTransport
{
public:
	UsbBotDevice();
	~UsbBotDevice() override;

	bool open(const std::string &path) override;
	void close() override;
	bool isOpen() const override { return handle_ != nullptr; }
	const std::string &path() const override { return path_; }
	bool command(std::span<const uint8_t> cdb, ScsiDir dir, std::span<uint8_t> data, unsigned timeoutMs) override;
	bool read(uint64_t lba, std::span<uint8_t> buf) override;
	bool write(uint64_t lba, std::span<const uint8_t> buf) override;
	bool isControl() const override { return control_; }

	static bool present();
	static bool presentUms();

private:
	bool bulk(uint8_t ep, uint8_t *data, int len, int &done, unsigned timeoutMs);
	bool reset();
	void allowRemoval();

	libusb_context *ctx_ = nullptr;
	libusb_device_handle *handle_ = nullptr;
	std::string path_;
	uint8_t epIn_ = 0x81;
	uint8_t epOut_ = 0x01;
	uint32_t tag_ = 1;
	bool control_ = false;
};
