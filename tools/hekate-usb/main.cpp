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

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "hekate.hpp"
#include "sha256.hpp"

namespace {

void usage()
{
	std::fprintf(stderr,
		"hekate-usb [-d /dev/sdX] [-u /dev/ttyUSBx] <command>\n"
		"  info\n"
		"  entries\n"
		"  text <message>\n"
		"  end | reboot | ofw | rcm | poweroff | reload   (reboot returns to hekate, ofw boots stock)\n"
		"  launch <index> [more]\n"
		"  ums <sd|boot0|boot1|gpp|emu-boot0|emu-boot1|emu-gpp> [rw]   (eMMC targets are read only unless rw)\n"
		"  screenshot [file.bmp]\n"
		"  tap <x> <y> [hold ms]\n"
		"  pad <a|b|x|y|up|down|left|right|l|r|plus|minus> [hold ms]\n"
		"  hash <lba> <sectors>\n"
		"  backup <file> [--lba N] [--sectors N] [--split] [--verify]\n"
		"  restore <file...> [--lba N] [--verify]\n");
}

int report(HekateDevice &dev, bool ok)
{
	if (!ok)
		std::fprintf(stderr, "%s\n", dev.lastError().c_str());
	return ok ? 0 : 1;
}

} // namespace

int main(int argc, char **argv)
{
	std::string path;
	std::string tty;
	std::vector<std::string> args;
	for (int i = 1; i < argc; i++)
	{
		if (!std::strcmp(argv[i], "-u") && i + 1 < argc)
			tty = argv[++i];
		else if (!std::strcmp(argv[i], "-d") && i + 1 < argc)
			path = argv[++i];
		else
			args.emplace_back(argv[i]);
	}
	if (args.empty())
	{
		usage();
		return 1;
	}

	HekateDevice dev;
	if (!(tty.empty() ? dev.open(path) : dev.openUart(tty)))
	{
		std::fprintf(stderr, "%s\n", dev.lastError().c_str());
		return 1;
	}
	const HekateInfo &i = dev.info();

	const std::string &cmd = args[0];
	if (cmd == "info")
	{
		std::printf("device      %s\n", dev.path().c_str());
		std::printf("protocol    %u\n", i.proto);
		std::printf("nyx         %s\n", i.nyxVersion().c_str());
		std::printf("soc         %s\n", i.soc ? "T210B01" : "T210");
		std::printf("lun         %s, %llu MB, %s\n", i.lunName().c_str(), (unsigned long long)i.lunSectors / 2048, i.lunRo ? "read only" : "read write");
		std::printf("sd          %llu MB\n", (unsigned long long)i.sdSectors / 2048);
		std::printf("emmc        %llu MB, serial %08X\n", (unsigned long long)i.emmcSectors / 2048, i.emmcSerial);
		return 0;
	}
	if (cmd == "charger")
	{
		static const unsigned limits[] = { 100, 150, 500, 900, 1200, 1500, 2000, 3000 };
		unsigned idx = 0;
		if (args.size() > 1)
			for (unsigned i = 0; i < 8; i++)
				if (std::stoul(args[1]) == limits[i])
					idx = i + 1;
		std::string text;
		if (!dev.charger(text, idx))
			return report(dev, false);
		std::printf("%s", text.c_str());
		return 0;
	}
	if (cmd == "typec")
	{
		std::string text;
		if (!dev.typec(text))
			return report(dev, false);
		std::printf("%s", text.c_str());
		return 0;
	}
	if (cmd == "entries")
	{
		std::vector<HekateEntry> list;
		if (!dev.entries(list))
			return report(dev, false);
		for (const auto &e : list)
			std::printf("%s %d  %s\n", e.moreCfg ? "ini " : "main", e.index, e.name.c_str());
		return 0;
	}
	if (cmd == "text" && args.size() > 1)
		return report(dev, dev.setText(args[1]));
	if (cmd == "end")
		return report(dev, dev.control(HekateAction::End));
	if (cmd == "reboot")
		return report(dev, dev.control(HekateAction::Reboot));
	if (cmd == "reload")
		return report(dev, dev.control(HekateAction::Reload));
	if (cmd == "ofw")
		return report(dev, dev.control(HekateAction::RebootOfw));
	if (cmd == "rcm" && i.soc)
	{
		std::fprintf(stderr, "Mariko units have no RCM\n");
		return 1;
	}
	if (cmd == "rcm")
		return report(dev, dev.control(HekateAction::RebootRcm));
	if (cmd == "poweroff")
		return report(dev, dev.control(HekateAction::PowerOff));
	if (cmd == "launch" && args.size() > 1)
	{
		bool more = args.size() > 2 && args[2] == "more";
		return report(dev, dev.control(more ? HekateAction::LaunchMoreCfg : HekateAction::Launch, (uint8_t)std::atoi(args[1].c_str())));
	}
	if (cmd == "ums" && args.size() > 1)
	{
		static const char *names[] = { "sd", "boot0", "boot1", "gpp", "emu-boot0", "emu-boot1", "emu-gpp" };
		bool rw = args.size() > 2 && args[2] == "rw";
		for (size_t k = 0; k < sizeof(names) / sizeof(names[0]); k++)
			if (args[1] == names[k])
				return report(dev, dev.startUms((HekateUms)k, k != 0 && !rw));
		usage();
		return 1;
	}
	if (cmd == "screenshot")
	{
		std::vector<uint8_t> px;
		if (!dev.screenshot(px))
			return report(dev, false);
		std::string file = args.size() > 1 ? args[1] : "nyx.bmp";
		if (!HekateDevice::saveBmp(file, px))
		{
			std::fprintf(stderr, "cannot write %s\n", file.c_str());
			return 1;
		}
		std::printf("%s\n", file.c_str());
		return 0;
	}
	if (cmd == "pad" && args.size() > 1)
	{
		static const struct { const char *name; uint32_t bit; } keys[] = {
			{ "y", 0 }, { "x", 1 }, { "b", 2 }, { "a", 3 }, { "r", 6 }, { "minus", 8 }, { "plus", 9 },
			{ "down", 16 }, { "up", 17 }, { "right", 18 }, { "left", 19 }, { "l", 22 }
		};
		uint32_t buttons = 0;
		for (const auto &k : keys)
			if (args[1] == k.name)
				buttons = 1u << k.bit;
		if (!buttons)
		{
			usage();
			return 1;
		}
		int hold = args.size() > 2 ? std::atoi(args[2].c_str()) : 100;
		if (!dev.pad(buttons))
			return report(dev, false);
		std::this_thread::sleep_for(std::chrono::milliseconds(hold));
		return report(dev, dev.pad(0));
	}
	if (cmd == "tap" && args.size() > 2)
	{
		uint16_t x = (uint16_t)std::atoi(args[1].c_str());
		uint16_t y = (uint16_t)std::atoi(args[2].c_str());
		int hold = args.size() > 3 ? std::atoi(args[3].c_str()) : 100;
		if (!dev.touch(x, y, true))
			return report(dev, false);
		std::this_thread::sleep_for(std::chrono::milliseconds(hold));
		return report(dev, dev.touch(x, y, false));
	}
	if (cmd == "hash" && args.size() > 2)
	{
		std::array<uint8_t, 32> h;
		uint32_t lba = (uint32_t)std::strtoull(args[1].c_str(), nullptr, 0);
		uint32_t sectors = (uint32_t)std::strtoull(args[2].c_str(), nullptr, 0);
		auto t0 = std::chrono::steady_clock::now();
		if (!dev.hash(lba, sectors, h))
			return report(dev, false);
		double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		std::printf("%s  %.1f MB/s\n", Sha256::hex(h).c_str(), (double)sectors * 512 / s / 1e6);
		return 0;
	}

	uint64_t lba = 0, sectors = 0;
	bool split = false, verify = false;
	std::vector<std::string> files;
	for (size_t k = 1; k < args.size(); k++)
	{
		if (args[k] == "--lba" && k + 1 < args.size())
			lba = std::strtoull(args[++k].c_str(), nullptr, 0);
		else if (args[k] == "--sectors" && k + 1 < args.size())
			sectors = std::strtoull(args[++k].c_str(), nullptr, 0);
		else if (args[k] == "--split")
			split = true;
		else if (args[k] == "--verify")
			verify = true;
		else
			files.push_back(args[k]);
	}

	auto t0 = std::chrono::steady_clock::now();
	auto progress = [&](const std::string &stage, uint64_t done, uint64_t total) {
		double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		std::fprintf(stderr, "\r%s %llu / %llu MB  %.1f MB/s   ", stage.c_str(), (unsigned long long)done >> 20, (unsigned long long)total >> 20, s > 0 ? (double)done / s / 1e6 : 0.0);
		return true;
	};

	if (cmd == "backup" && files.size() == 1)
	{
		bool ok = dev.backup(files[0], lba, sectors, split, verify, progress);
		std::fprintf(stderr, "\n");
		return report(dev, ok);
	}
	if (cmd == "restore" && !files.empty())
	{
		bool ok = dev.restore(files, lba, verify, progress);
		std::fprintf(stderr, "\n");
		return report(dev, ok);
	}

	usage();
	return 1;
}
