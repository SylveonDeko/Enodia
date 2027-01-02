include ./../toolchain.inc

################################################################################

NYX_LOAD_ADDR := 0x81000000
NYX_MAGIC := 0x43544347 #"GCTC"
include ./../Versions.inc

################################################################################

TARGET := nyx
BUILDDIR := ./../build/$(TARGET)
OUTPUTDIR := ./../output
SOURCEDIR = nyx_gui
BDKDIR := bdk
BDKINC := -I../$(BDKDIR) -I$(BUILDDIR)
VPATH = $(dir $(wildcard ./$(SOURCEDIR)/)) $(dir $(wildcard ./$(SOURCEDIR)/*/)) $(dir $(wildcard ./$(SOURCEDIR)/*/*/))
VPATH += $(dir $(wildcard ./$(SOURCEDIR)/*/*/*/)) $(dir $(wildcard ./$(SOURCEDIR)/*/*/*/*/))
VPATH += $(dir $(wildcard ../$(BDKDIR)/)) $(dir $(wildcard ../$(BDKDIR)/*/)) $(dir $(wildcard ../$(BDKDIR)/*/*/)) $(dir $(wildcard ../$(BDKDIR)/*/*/*/))

# Track compiler flags
TRACK_CFLAGS = $(BUILDDIR)/.cflags
TRACK_LDFLAGS = $(BUILDDIR)/.ldflags

# Main and graphics.
OBJS =  start64 arch libc nyx heap gfx \
		gui gui_info gui_tools gui_options gui_bt gui_dock gui_entries gui_files gui_jctest gui_bootcheck gui_emmc_tools gui_emummc_tools gui_tools_partition_manager \
		fe_emummc_tools fe_emmc_tools

# Hardware.
OBJS += actmon ccplex clock di vic i2c timer \
		gpio  pinmux pmc se sha256_ce uart \
		fuse kfuse \
		mc sdram ramdisk \
		sdmmc sdmmc_driver emmc sd nx_emmc_bis \
		bm92t36 bq24193 max17050 max7762x max77620-rtc regulator_5v \
		touch joycon tmp451 fan \
		usbd xusbd usb_descriptors usb_gadget_ums usb_gadget_hid usb_hekate usb_gadget_ctrl bt dp \
		hw_init

# Utilities.
OBJS += btn dirlist ianos ini util config sprintf

# Horizon.
OBJS += hos hos_save hos_save_fs pkg1 pkg2

# Libraries.
OBJS += diskio ff ffunicode ffsystem \
		elfload elfreloc_aarch64 blz \
		nyx_font_20 nyx_font_24 nyx_font_30 nyx_font_mono nyx_font_mono_24 nyx_symbol_20 nyx_symbol_30 nyx_symbol_120 \
		nyx_theme

OBJS := $(addsuffix .o, $(OBJS))
OBJS := $(addprefix $(BUILDDIR)/, $(OBJS))

LVGLDIR   := ../$(BDKDIR)/libs/lvgl
LVGLSRCS  := $(shell find $(LVGLDIR)/src -name '*.c')
LVGLOBJS  := $(patsubst $(LVGLDIR)/%.c, $(BUILDDIR)/lvgl/%.o, $(LVGLSRCS))
OBJS      += $(LVGLOBJS)

GFX_INC   := '"../nyx/$(SOURCEDIR)/gfx/gfx.h"'
FFCFG_INC := '"../nyx/$(SOURCEDIR)/libs/fatfs/ffconf.h"'

################################################################################

CUSTOMDEFINES := -DNYX_LOAD_ADDR=$(NYX_LOAD_ADDR) -DNYX_MAGIC=$(NYX_MAGIC)
CUSTOMDEFINES += -DEN_VER_STR='"$(ENVERSION_MAJOR).$(ENVERSION_MINOR).$(ENVERSION_HOTFX)"'
CUSTOMDEFINES += -DNYX_VER_MJ=$(NYXVERSION_MAJOR) -DNYX_VER_MN=$(NYXVERSION_MINOR) -DNYX_VER_HF=$(NYXVERSION_HOTFX) -DNYX_VER_RL=$(NYXVERSION_REL)

# BDK defines.
CUSTOMDEFINES += -DBDK_MINERVA_CFG_FROM_RAM -DBDK_HW_EXTRA_DEINIT -DBDK_SDMMC_EXTRA_PRINT -DBDK_SDMMC_UHS_DDR200_SUPPORT
CUSTOMDEFINES += -DGFX_INC=$(GFX_INC) -DFFCFG_INC=$(FFCFG_INC)

#CUSTOMDEFINES += -DDEBUG

# UART Logging: Max baudrate 12.5M. Disables Joycon on Nyx if UARTB or UARTC.
# DEBUG_UART_PORT - 0: UART_A, 1: UART_B, 2: UART_C.
#CUSTOMDEFINES += -DDEBUG_UART_BAUDRATE=115200 -DDEBUG_UART_INVERT=0 -DDEBUG_UART_PORT=0

# LvGL UART LOG.
#CUSTOMDEFINES += -DDEBUG_UART_LV_LOG

CC      := clang
OBJCOPY := llvm-objcopy
TOOLCHAIN_CFLAGS :=
OUTPUTBIN := $(TARGET).bin
LINK_LD   := arch64/link.ld
VPATH += ./arch64/
ARCH := --target=aarch64-none-elf -march=armv8-a+crypto -Wall -Wsign-compare -Wtype-limits -Wno-array-bounds -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast -Wno-unused-function
CFLAGS = $(ARCH) -O2 -g -ffreestanding -nostdlib -fno-stack-protector -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -fomit-frame-pointer -std=gnu11 -isystem arch64/include $(CUSTOMDEFINES)
LDFLAGS = --target=aarch64-none-elf -nostdlib -fuse-ld=lld -Wl,--gc-sections -Wl,--defsym=NYX_LOAD_ADDR=$(NYX_LOAD_ADDR)
$(BUILDDIR)/libc.o: CFLAGS += -fno-builtin
$(BUILDDIR)/arch.o: CFLAGS += -mgeneral-regs-only

ifndef NYXECHO
T := $(shell $(MAKE) $(BUILDDIR)/$(TARGET).elf --no-print-directory -nrRf $(firstword $(MAKEFILE_LIST)) NYXECHO="NYXOBJ" | grep -c "NYXOBJ")

N := x
C = $(words $N)$(eval N := x $N)
NYXECHO = echo -ne "\r`expr "  [\`expr $C '*' 100 / $T\`" : '.*\(....\)$$'`%]\033[K"
endif

################################################################################

.PHONY: all clean

all: $(OUTPUTBIN)
	@echo "--------------------------------------"
	@echo -n "Nyx size: "
	$(eval BIN_SIZE = $(shell wc -c < $(OUTPUTDIR)/$(OUTPUTBIN)))
	@echo $(BIN_SIZE)" Bytes"
	@echo "--------------------------------------"

clean:
	@rm -rf $(OBJS)
	@rm -rf $(BUILDDIR)
	@rm -rf $(OUTPUTDIR)

$(OUTPUTBIN): $(BUILDDIR)/$(TARGET).elf
	@$(OBJCOPY) -S -O binary $< $(OUTPUTDIR)/$@
	@truncate -s $$(( 0x$$(llvm-nm $< | awk '$$3 == "__bss_end" {print $$1}') - $(NYX_LOAD_ADDR) )) $(OUTPUTDIR)/$@
	@printf 'NSYM' >> $(OUTPUTDIR)/$@
	@llvm-nm -n --defined-only $< | awk '$$2 ~ /^[tT]$$/ {print substr($$1, 9), $$3}' >> $(OUTPUTDIR)/$@
	@printf '\0' >> $(OUTPUTDIR)/$@

$(BUILDDIR)/$(TARGET).elf: $(OBJS) $(TRACK_LDFLAGS)
	@echo -ne "\r[100%] Linking $(TARGET).elf\033[K"
	@$(CC) $(LDFLAGS) -T $(LINK_LD) $(OBJS) -o $@
	@printf "\n$(TARGET) was built with the following flags:\nCFLAGS:  $(CFLAGS)\nLDFLAGS: $(LDFLAGS)\n"

$(BUILDDIR)/%.o: %.c $(TRACK_CFLAGS) | $(BUILDDIR)
	@$(NYXECHO) Building $@
	@$(CC) $(CFLAGS) $(TOOLCHAIN_CFLAGS) $(BDKINC) -MMD -MP -c $< -o $@

$(BUILDDIR)/lvgl/%.o: $(LVGLDIR)/%.c $(TRACK_CFLAGS) | $(BUILDDIR)
	@$(NYXECHO) Building $@
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(TOOLCHAIN_CFLAGS) $(BDKINC) -MMD -MP -c $< -o $@

$(BUILDDIR)/%.o: %.S $(TRACK_CFLAGS) | $(BUILDDIR)
	@$(NYXECHO) Building $@
	@$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILDDIR):
	@mkdir -p "$(BUILDDIR)"
	@mkdir -p "$(OUTPUTDIR)"

# Non objects change detectors.
$(TRACK_CFLAGS): $(BUILDDIR)
	@echo '$(CFLAGS)' | cmp -s - $@ || echo '$(CFLAGS)' > $@
$(TRACK_LDFLAGS): $(BUILDDIR)
	@echo '$(LDFLAGS)' | cmp -s - $@ || echo '$(LDFLAGS)' > $@
-include $(OBJS:.o=.d)
