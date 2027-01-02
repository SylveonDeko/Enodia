# Enodia

Enodia is a fork of [hekate](https://github.com/CTCaer/hekate) by CTCaer, currently based on 6.5.6. Your existing `hekate_ipl.ini` and `bootloader/ini/` work with it as they are.

Please report bugs here, not to hekate.

![Enodia home screen](docs/screenshots/home.png)

- [What's different from hekate](#whats-different-from-hekate)
- [Installing](#installing)
- [Bootloader folders and files](#bootloader-folders-and-files)
- [Bootloader configuration](#bootloader-configuration)
  * [Global configuration keys/values](#global-configuration-keysvalues-section-config)
  * [Boot entry key/value combinations](#boot-entry-keyvalue-combinations)
  * [Boot entry key/value combinations for Exosphère](#boot-entry-keyvalue-combinations-for-exosphère)
  * [Payload storage](#payload-storage)
  * [Nyx Configuration keys/values](#nyx-configuration-keysvalues-nyxini)
- [Building](#building)
- [enodia-usb](#enodia-usb)



## What's different from hekate

- Nyx runs in 64-bit on the main CPU cores instead of the BPMP and uses LVGL 9 with a new theme.
- USB mass storage runs over USB 3.0 with write caching and read ahead, and SD cards that support DDR200 use it.
- eMMC backups and restores are faster and show the transfer rate as they go.
- With Bluetooth on, detached Joy-Cons reconnect on their own once you've attached each one to save its pairing. Joy-Cons and Pro Controllers already paired in HOS are imported too.
- Nyx shows up on a TV through the official dock and through USB-C hubs or adapters with DP alt mode, at 1080p or 720p.
- With USB Control on, you can drive Nyx from a PC with [enodia-usb](#enodia-usb), over USB or over serial on the right Joy-Con rail.
- Boot entries can be shown as a list instead of icons, and you can reorder, hide, add, edit or delete them from Nyx. You can also boot an entry just once, or have Nyx autoboot whichever one you launched last.
- The File Browser in Tools works on the files on your SD card. It edits text and ini files and opens BMPs.
- Boot Check in Tools tells you if the Atmosphère on your SD card supports the firmware on the sysMMC and the emuMMC.
- Console Info shows each Joy-Con's battery level and firmware and has a test for the buttons and stick drift. Its microSD page can test the card's read and write speed.
- The Appearance page of Options has a wallpaper picker, corner styles and a larger text size, along with high contrast and reduce motion.
- The Layout setting in Appearance brings back the hekate tab layout for anyone used to it.
- The Layout setting in Appearance brings back the hekate tab layout for anyone used to it.
- L and R switch tabs and Home closes the open window, while the d-pad moves to whatever is closest in the direction you press.
- Exception screens show the registers of the faulting code.

<img src="docs/screenshots/tools.png" width="49%" alt="Tools tab"> <img src="docs/screenshots/info.png" width="49%" alt="Console Info tab">

Launch List starts off and you can turn it on in the Launch page of Options. USB Control and Bluetooth start off too and are in the Connections page. Settings are saved as you change them. Under Console Info, the Controllers page shows whether the Joy-Cons are attached and the Bluetooth page shows whether the chip is running with its patch.

<img src="docs/screenshots/settings.png" width="49%" alt="Connections page of Options with the USB Control and Bluetooth toggles"> <img src="docs/screenshots/controllers.png" width="49%" alt="Controllers page of Console Info">



## Installing

Copy the `bootloader` folder from the release zip to the root of your SD card. If you're coming from hekate, merge it over what's there. Then inject `enodia.bin` instead of `hekate.bin`, or put it wherever your modchip loads its payload from.

With USB Control on, `enodia-usb update` installs the latest nightly and `enodia-usb update <tag>` installs that release.

Nightly builds of main are posted as the Nightly prerelease.

To have Atmosphère's reboot to payload come back to Enodia, set `updater2p=1` and boot HOS once.



## Bootloader folders and files

| Folder/File              | Description                                                           |
| ------------------------ | --------------------------------------------------------------------- |
| bootloader               | Main folder.                                                          |
|  \|__ bootlogo.bmp       | It is used if no `logopath` key is found. User provided. Can be skipped. |
|  \|__ hekate_ipl.ini     | Main bootloader configuration and boot entries in `Launch` menu. Shared with hekate. |
|  \|__ nyx.ini            | Nyx GUI configuration                                                 |
|  \|__ patches.ini        | Add external patches. Can be skipped. A template can be found [here](./res/patches_template.ini) |
| bootloader/enodia/       | Enodia's own binaries. !Important!                                    |
|  \|__ bcm4356.hcd        | Bluetooth chip firmware patch.                                        |
|  \|__ bluetooth.bin      | Saved controller pairings. Created by Nyx.                            |
|  \|__ libsys_bt.bso      | Bluetooth module.                                                     |
|  \|__ libsys_bt64.bso    | Bluetooth module for the 64-bit Nyx.                                  |
|  \|__ libsys_lp0.bso     | LP0 (sleep mode) module.                                              |
|  \|__ libsys_minerva.bso | Minerva Training Cell. Used for DRAM Frequency training.              |
|  \|__ nyx.bin            | Nyx, the GUI.                                                         |
|  \|__ update.bin         | If newer, it is loaded at boot. Normally for modchips. Auto updated and created at first boot. |
| bootloader/ini/          | For individual inis. `More configs` menu. Autoboot is supported.   |
| bootloader/res/          | Nyx user resources. Icons and more.                                   |
|  \|__ background.bmp     | Nyx - Custom background. User provided.                               |
|  \|__ icon_switch.bmp    | Nyx - Default icon for CFWs.                                          |
|  \|__ icon_payload.bmp   | Nyx - Default icon for Payloads.                                      |
| bootloader/sys/          | Files shared with hekate. !Important!                                 |
|  \|__ emummc.kipm        | emuMMC KIP1 module.                                                   |
|  \|__ thk.bin            | Atmosphère Tsec Hovi Keygen.                                          |
|  \|__ /l4t/              | Folder with firmware relevant to L4T (Linux/Android).                 |
| bootloader/screenshots/  | Folder where Nyx screenshots are saved                                |
| bootloader/payloads/     | For the `Payloads` menu. All CFW bootloaders, tools, Linux payloads are supported. Autoboot only supported by including them into an ini. |
| bootloader/libtools/     | Reserved                                                              |



## Bootloader configuration

The bootloader can be configured via `Nyx` -> `Options` or 'bootloader/hekate_ipl.ini'. The special section 'config' controls the actual global configuration. Any other ini section represents a boot entry and can only be edited manually via the ini.


There are four possible type of entries. "**[ ]**": Boot entry, "**{ }**": Caption, "**#**": Comment, "*newline*": .ini cosmetic newline.


**You can find a template [Here](./res/hekate_ipl_template.ini)**


### Global configuration keys/values (section *[config]*)

Use `Options` in Nyx to edit the following configuration:

| Config option      | Description                                                    |
| ------------------ | -------------------------------------------------------------- |
| autoboot=0         | 0: Disable, #: Boot entry number to auto boot.                 |
| autoboot_list=0    | 0: Read `autoboot` boot entry from hekate_ipl.ini, 1: Read from ini folder (ini files are ASCII ordered). |
| bootwait=3         | 0: Disable (It also disables bootlogo. Having **VOL-** pressed since injection goes to menu.), #: Time to wait for **VOL-** to enter menu. Max: 20s. |
| autohosoff=1       | 0: Disable, 1: If woke up from HOS via an RTC alarm, shows logo, then powers off completely, 2: No logo, immediately powers off.|
| autonogc=1         | 0: Disable, 1: Automatically applies nogc patch if unburnt fuses found and a >= 4.0.0 HOS is booted. |
| updater2p=0        | 0: Disable, 1: Force updates (if needed) the reboot2payload binary to be Enodia. |
| backlight=100      | Screen backlight level. 0-255.                                 |
| ------------------ | --------- *The following can be edited via ini only* --------- |
| noticker=0         | 0: Animated line is drawn during custom bootlogo, signifying time left to skip to menu. 1: Disable. |
| bootprotect=0      | 0: Disable, 1: Protect bootloader folder from being corrupted by disallowing reading or editing in HOS. |


### Boot entry key/value combinations

A boot entry needs to be manually added/edited with the user's chosen key/value combos.

| Config option          | Description                                                |
| ---------------------- | ---------------------------------------------------------- |
| warmboot={FILE path}   | Replaces the warmboot binary                               |
| secmon={FILE path}     | Replaces the security monitor binary                       |
| kernel={FILE path}     | Replaces the kernel binary                                 |
| kip1={FILE path}       | Replaces/Adds kernel initial process. Multiple can be set. |
| kip1={FOLDER path}/*   | Loads every .kip/.kip1 inside a folder. Compatible with single kip1 keys. |
| pkg3={FILE path}       | Takes an Atmosphere `package3` binary and `extracts` all needed parts from it. kips, exosphere, warmboot and mesophere. |
| fss0={FILE path}       | Same as above. !Deprecated! |
| pkg3ex=1               | Enables loading of experimental content from a PKG3/FSS0 storage |
| pkg3kip1skip={KIP name} | Skips loading a kip from `pkg3`/`fss0`. Allows multiple and `,` as separator. The name must exactly match the name in `PKG3`. |
| exofatal={FILE path}   | Replaces the exosphere fatal binary for Mariko             |
| ---------------------- | ---------------------------------------------------------- |
| kip1patch=patchname    | Enables a kip1 patch. Allows multiple and `,` as separator. If actual patch is not found, a warning will show up. |
| emupath={FOLDER path}  | Forces emuMMC to use the selected one. (=emuMMC/RAW1, =emuMMC/SD00, etc). emuMMC must be created by hekate or Enodia because it uses the raw_based/file_based files. |
| emummcforce=1          | Forces the use of emuMMC. If emummc.ini is disabled or not found, then it causes an error. |
| emummc_force_disable=1 | Disables emuMMC, if it's enabled.                           |
| stock=1                | OFW through the bootloader. Disables unneeded kernel patching and CFW kips when running stock. `If emuMMC is enabled, emummc_force_disable=1` is required. emuMMC is not supported on stock. If additional KIPs are needed other than OFW's, you can define them with `kip1` key. No kip should be used that relies on Atmosphère patching, because it will hang. If `NOGC` is needed, use `kip1patch=nogc`. |
| fullsvcperm=1          | Disables SVC verification (full services permission). Doesn't work with Mesosphere as kernel. |
| debugmode=1            | Enables Debug mode. Obsolete when used with exosphere as secmon. |
| kernelprocid=1         | Enables stock kernel process id send/recv patching. Not needed when `pkg3`/`fss0` is used. |
| ---------------------- | ---------------------------------------------------------- |
| payload={FILE path}    | Payload launching. Tools, Android/Linux, CFW bootloaders, etc. Any key above when used with that, doesn't get into account. |
| ---------------------- | ---------------------------------------------------------- |
| l4t=1                  | L4T Linux/Android native launching.                        |
| boot_prefixes={FOLDER path} | L4T bootstack directory.                              |
| ram_oc=0               | L4T RAM Overclocking. Check README_CONFIG.txt for more info. |
| ram_oc_vdd2=1100       | L4T RAM VDD2 Voltage. Set VDD2 (T210B01) or VDD2/VDDQ (T210) voltage. 1050-1175. |
| ram_oc_vddq=600        | L4T RAM VDDQ Voltage. Set VDDQ (T210B01). 550-650.         |
| uart_port=0            | Enables logging on serial port for L4T uboot/kernel.       |
| sld_type=0x31444C53    | Controls the type of seamless display support. 0x0: Disable, 0x31444C53: L4T seamless display. |
| Additional keys        | Each distro supports more keys. Check README_CONFIG.txt  for more info. |
| ---------------------- | ---------------------------------------------------------- |
| bootwait=3             | Overrides global bootwait from `[config]`.                 |
| id=IDNAME              | Identifies boot entry for forced boot via id. Max 7 chars. |
| logopath={FILE path}   | If it exists, it will load the specified bitmap. Otherwise `bootloader/bootlogo.bmp` will be used if exists |
| icon={FILE path}       | Force Nyx to use the icon defined here. If this is not found, it will check for a bmp named as the boot entry ([Test 2] -> `bootloader/res/Test 2.bmp`). Otherwise defaults will be used. |


**Note1**: When using the wildcard (`/*`) with `kip1` you can still use the normal `kip1` after that to load extra single kips.

**Note2**: When using PKG3/FSS0 it parses exosphere, warmboot and all core kips. You can override the first 2 by using `secmon`/`warmboot` after defining `pkg3`/`fss0`.
You can define `kip1` to load an extra kip or many via the wildcard (`/*`) usage.

**Warning**: Careful when you override *pkg3/fss core* kips with `kip1`.
That's in case the kips are incompatible between them. If compatible, you can override `pkg3`/`fss0` kips with no issues (useful for testing with intermediate kip changes). In such cases, the `kip1` line must be **after** `pkg3`/`fss0` line.


### Boot entry key/value combinations for Exosphère

The following can be paired together with a HOS boot entry:

| Config option          | Description                                                |
| ---------------------- | ---------------------------------------------------------- |
| nouserexceptions=1     | Disables usermode exception handlers when paired with Exosphère. |
| userpmu=1              | Enables user access to PMU when paired with Exosphère.     |
| cal0blank=1            | Overrides Exosphère config `blank_prodinfo_{sys/emu}mmc`. If that key doesn't exist, `exosphere.ini` will be used. |
| cal0writesys=1         | Overrides Exosphère config `allow_writing_to_cal_sysmmc`. If that key doesn't exist, `exosphere.ini` will be used. |
| usb3force=1            | Overrides system settings mitm config `usb30_force_enabled`. If that key doesn't exist, `system_settings.ini` will be used. |
| memmode=1              | Enables boot config memory mode for retail units. By default, max ram is limited to 4GB. Enabling this will automatically choose size. |


**Note**: `cal0blank`, `cal0writesys`, `usb3force`, as stated override the `exosphere.ini` or `system_settings.ini`. 0: Disable, 1: Enable, Key Missing: Use original value.


**Note2**: `blank_prodinfo_{sys/emu}mmc`, `allow_writing_to_cal_sysmmc` and `usb30_force_enabled` in `exosphere.ini` and `system_settings.ini` respectively, are the only atmosphere config keys that can affect the boot configuration externally, **if** the equivalent keys in `hekate_ipl.ini` are missing.


## Payload storage

Enodia has a boot storage in the binary that helps it configure it outside of BPMP environment:

| Offset / Name           | Description                                                       |
| ----------------------- | ----------------------------------------------------------------- |
| '0x94' boot_cfg         | bit0: `Force AutoBoot`, bit1: `Show launch log`, bit2: `Boot from ID`, bit3: `Boot to emuMMC`. |
| '0x95' autoboot         | If `Force AutoBoot`, 0: Force go to menu, else boot that entry.   |
| '0x96' autoboot_list    | If `Force AutoBoot` and `autoboot` then it boots from ini folder. |
| '0x97' extra_cfg        | When menu is forced: bit5: `Run UMS`.                             |
| '0x98' xt_str[128]      | Depends on the set cfg bits.                                      |
| '0x98' ums[1]           | When `Run UMS` is set, it will launch the selected UMS. 0: SD, 1/2/3: eMMC BOOT0/BOOT1/GPP, 4/5/6: emuMMC BOOT0/BOOT1/GPP,  |
| '0x98' id[8]            | When `Boot from ID` is set, it will search all inis automatically and find the boot entry with that id and boot it. Must be NULL terminated. |
| '0xA0' emummc_path[120] | When `Boot to emuMMC` is set, it will override the current emuMMC (boot entry or emummc.ini). Must be NULL terminated. |


## Nyx Configuration keys/values (nyx.ini)

Use `Options` in Nyx to edit the following configuration:

| Config option      | Description                                                |
| ------------------ | ---------------------------------------------------------- |
| themebg=2d2d2d     | Sets Nyx background color in HEX. 0x0B0B0B to 0xC7C7C7.    |
| themecolor=167     | Sets Nyx color of text highlights.                         |
| entries5col=0      | 1: Sets Launch entry columns from 4 to 5 per line. For a total of 10 entries. |
| timeoffset=0       | Sets time offset in HEX. Must be in epoch format           |
| timedst=1          | Enables automatic daylight saving hour adjustment          |
| homescreen=0       | Sets home screen. 0: Home menu, 1: All configs (merges Launch and More configs), 2: Launch, 3: More Configs. |
| verification=1     | 0: Disable Backup/Restore verification, 1: Sparse (block based, fast and mostly reliable), 2: Full (sha256 based, slow and 100% reliable). |
| launchlist=0       | 1: Shows boot entries as one list instead of icons and marks the autoboot entry. |
| usbctrl=0          | 1: Lets a PC control Nyx over USB with `enodia-usb` while it is idle. |
| bluetooth=0        | 1: Reconnects detached Joy-Cons and Pro Controllers wirelessly while Nyx runs. |
| bootlast=0         | 1: Sets autoboot to the entry you launched last.           |
| tvmode=0           | TV resolution for DP alt mode. 0: 1080p, 1: 720p.          |
| wallpaper=         | Path of a BMP to use as the background, or `none`. Empty uses `bootloader/res/background.bmp`. |
| corners=0          | 0: Rounded, 1: Subtle, 2: Square.                          |
| textsize=0         | 1: Large text.                                             |
| contrast=0         | 1: High contrast.                                          |
| reducemotion=0     | 1: Turns off animations.                                   |
| layout=0           | 0: Sidebar, 1: Classic hekate layout.                      |
| ------------------ | ----- *The following can be edited via nyx.ini only* ----- |
| umsemmcrw=0        | 1: eMMC/emuMMC UMS will be mounted as writable by default. |
| jcdisable=0        | 1: Disables Joycon driver completely.                      |
| jcforceright=0     | 1: Forces right joycon to be used as main mouse control.   |
| uartctrl=0         | 1: Takes the same commands as USB control over serial on the right Joy-Con rail, at 115200 baud. The right rail is kept for it while this is on. |
| bpmpclock=1        | 0: Auto, 1: 589 MHz, 2: 576 MHz, 3: 563 MHz, 4: 544 MHz, 5: 408 MHz. Use 2 to 5 if Nyx hangs or some functions like UMS/Backup Verification fail. |




## Building

You'll need devkitARM or your distro's `arm-none-eabi-gcc` for the bootloader, plus clang and lld for Nyx. Run `make` in the repo root and everything ends up in `output/`.



## enodia-usb

`tools/enodia-usb` is a small Linux tool for talking to Nyx over USB. Nightly releases include it along with the GUI as an AppImage. To build it yourself you need libusb, plus Qt 6.5 or newer for the GUI.

```
cmake -S tools/enodia-usb -B tools/enodia-usb/build
cmake --build tools/enodia-usb/build
sudo cp tools/enodia-usb/70-enodia-usb.rules /etc/udev/rules.d/
```

Turn on USB Control in the Connections page of Options, plug the Switch in and run `enodia-usb` with no arguments to see what it can do. Besides controlling Nyx, it can push and pull files on the SD card and install a release zip. `enodia-usb time` sets the console's clock from the PC. For serial, set `uartctrl=1` in `nyx.ini` and pass `-u` with your serial adapter, like `enodia-usb -u /dev/ttyUSB0 info`.



## Credits

```
Enodia  (c) 2026,      SylveonDeko.
        Based on hekate.

hekate  (c) 2018,      naehrwert, st4rk.
        (c) 2018-2026, CTCaer.

Nyx GUI (c) 2019-2026, CTCaer.

Thanks to: derrek, nedwill, plutoo, shuffle2, smea, thexyz, yellows8.
Greetings to: fincs, hexkyz, SciresM, Shiny Quagsire, WinterMute.

Open source and free packages used:
 - Littlev Graphics Library,
   Copyright (c) 2016-2018 Gabor Kiss-Vamosi
 - FatFs R0.13c,
   Copyright (c) 2006-2018, ChaN
   Copyright (c) 2018-2022, CTCaer
 - bcl-1.2.0,
   Copyright (c) 2003-2006, Marcus Geelnard
 - blz,
   Copyright (c) 2018, SciresM
 - elfload,
   Copyright (c) 2014 Owen Shepherd,
   Copyright (c) 2018 M4xw

                         ___
                      .-'   `'.
                     /         \
                     |         ;
                     |         |           ___.--,
            _.._     |0) = (0) |    _.---'`__.-( (_.
     __.--'`_.. '.__.\    '--. \_.-' ,.--'`     `""`
    ( ,.--'`   ',__ /./;   ;, '.__.'`    __
    _`) )  .---.__.' / |   |\   \__..--""  """--.,_
   `---' .'.''-._.-'`_./  /\ '.  \ _.--''````'''--._`-.__.'
         | |  .' _.-' |  |  \  \  '.               `----`
          \ \/ .'     \  \   '. '-._)
           \/ /        \  \    `=.__`'-.
           / /\         `) )    / / `"".`\
     , _.-'.'\ \        / /    ( (     / /
      `--'`   ) )    .-'.'      '.'.  | (
             (/`    ( (`          ) )  '-;   [switchbrew]
```
