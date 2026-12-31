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
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

class Sha256
{
public:
	Sha256();
	void update(std::span<const uint8_t> data);
	std::array<uint8_t, 32> finish();
	static std::string hex(std::span<const uint8_t> digest);

private:
	void block(const uint8_t *p);

	uint32_t state_[8];
	uint8_t  buf_[64];
	size_t   bufLen_ = 0;
	uint64_t total_  = 0;
};
