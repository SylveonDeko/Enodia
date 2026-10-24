include ../../toolchain.inc

TARGET := libsys_bt
BUILDDIR := ../../build/$(TARGET)
OUTPUTDIR := ../../output
BDKDIR := bdk
BDKINC := -I../../$(BDKDIR)

# Track compiler flags
TRACK_CFLAGS = $(BUILDDIR)/.cflags
TRACK_LDFLAGS = $(BUILDDIR)/.ldflags

SRCS := bt_hci bt_mod
OBJS := $(addprefix $(BUILDDIR)/, $(addsuffix .o, $(SRCS)))
OBJS64 := $(addprefix $(BUILDDIR)/a64/, $(addsuffix .o, $(SRCS)))

ARCH := -march=armv4t -mtune=arm7tdmi -mthumb-interwork
CFLAGS = $(ARCH) -O2 -nostdlib -fpie -ffunction-sections -fdata-sections -fomit-frame-pointer -fno-tree-loop-distribute-patterns -std=gnu11 -Wall -Wsign-compare $(CUSTOMDEFINES)
LDFLAGS = $(ARCH) -fpie -pie -nostartfiles -lgcc -Wl,-z,max-page-size=256

ARCH64 := --target=aarch64-none-elf -march=armv8-a
CFLAGS64 = $(ARCH64) -O2 -ffreestanding -nostdlib -fpie -fvisibility=hidden -fno-builtin -fno-stack-protector -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -fomit-frame-pointer -std=gnu11 -Wall -Wsign-compare -Wno-unused-function -isystem ../../nyx/arch64/include $(CUSTOMDEFINES)
LDFLAGS64 = $(ARCH64) -nostdlib -fuse-ld=lld -Wl,-pie -Wl,--no-dynamic-linker -Wl,-z,max-page-size=256 -Wl,--gc-sections

.PHONY: all

all: $(TARGET).bso $(TARGET)64.bso

$(BUILDDIR)/%.o: ./%.c $(TRACK_CFLAGS)
	@$(CC) $(CFLAGS) $(TOOLCHAIN_CFLAGS) $(BDKINC) -MMD -MP -c $< -o $@

$(BUILDDIR)/a64/%.o: ./%.c $(TRACK_CFLAGS)
	@mkdir -p "$(BUILDDIR)/a64"
	@clang $(CFLAGS64) $(BDKINC) -MMD -MP -c $< -o $@

$(TARGET).bso: $(OBJS) $(TRACK_LDFLAGS)
	@$(CC) $(LDFLAGS) -e bt_mod_entry $(OBJS) -o $(OUTPUTDIR)/$(TARGET).bso
	@$(STRIP) -g $(OUTPUTDIR)/$(TARGET).bso
	@echo "Built module: "$(TARGET)".bso"

$(TARGET)64.bso: $(OBJS64) $(TRACK_LDFLAGS)
	@clang $(LDFLAGS64) -Wl,-e,bt_mod_entry $(OBJS64) -o $(OUTPUTDIR)/$(TARGET)64.bso
	@llvm-strip -g $(OUTPUTDIR)/$(TARGET)64.bso
	@echo "Built module: "$(TARGET)"64.bso"

$(BUILDDIR):
	@mkdir -p "$(BUILDDIR)"

# Non objects change detectors.
$(TRACK_CFLAGS): $(BUILDDIR)
	@echo '$(CFLAGS) $(CFLAGS64)' | cmp -s - $@ || echo '$(CFLAGS) $(CFLAGS64)' > $@
$(TRACK_LDFLAGS): $(BUILDDIR)
	@echo '$(LDFLAGS) $(LDFLAGS64)' | cmp -s - $@ || echo '$(LDFLAGS) $(LDFLAGS64)' > $@
-include $(OBJS:.o=.d) $(OBJS64:.o=.d)
