ifeq ($(strip $(DEVKITARM)),)
PREFIX  := arm-none-eabi-
CC      := $(PREFIX)gcc
CXX     := $(PREFIX)g++
AS      := $(PREFIX)as
AR      := $(PREFIX)gcc-ar
OBJCOPY := $(PREFIX)objcopy
STRIP   := $(PREFIX)strip
NM      := $(PREFIX)gcc-nm
RANLIB  := $(PREFIX)gcc-ranlib
# Distro toolchains ship picolibc, whose headers do not pull in stdint on their own.
TOOLCHAIN_CFLAGS := -include stdint.h
else
include $(DEVKITARM)/base_rules
endif
