# SRAM-only mock build. No physical DDR or MMIO access; never a loader.
O := out/ddr528-dry
D := boot/ddr_cold
A := boot/sram_app
HOST_CC ?= cc
AARCH64_CC ?= clang --target=aarch64-none-elf
AARCH64_LD ?= ld.lld
AARCH64_OBJCOPY ?= llvm-objcopy
NAMES := first528 probe528 second528 second528_plan ctl528 phy528 dfi_fragments freq528 ca_scan train528 train528_mode8 lp4x_geometry post528_50bc post528_recovered post528_scheduler posttrain post528_walk post528_late_channel post528_scan_boundary post528_scan_score post528_scan_sweep map528 post528_finalize post528_late main528_flow test_main528_flow
SRC := $(addprefix $(D)/,$(addsuffix .c,$(NAMES)))
OBJS := $(addprefix $(O)/,$(addsuffix .o,$(NAMES))) $(O)/entry.o $(O)/memops.o
HDR := $(wildcard $(D)/*.h)
CFLAGS := -Os -std=c11 -Wall -Wextra -Werror -ffreestanding -fpie -fno-builtin -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only -mstrict-align -fstack-usage
.PHONY: all check clean
all: $(O)/main528-dry.bin
$(O):
	mkdir -p $@
$(O)/%.o: $(D)/%.c $(HDR) | $(O)
	$(AARCH64_CC) $(CFLAGS) -DMAIN528_SRAM -c $< -o $@
$(O)/entry.o: $(A)/main528_dry_entry.S | $(O)
	$(AARCH64_CC) -c $< -o $@
$(O)/memops.o: $(A)/ddr_memops.c | $(O)
	$(AARCH64_CC) $(CFLAGS) -c $< -o $@
$(O)/main528-dry.elf: $(OBJS) boot/sram/link.ld
	$(AARCH64_LD) --no-undefined -T boot/sram/link.ld -Map=$(O)/main528-dry.map -o $@ $(OBJS)
$(O)/main528-dry.bin: $(O)/main528-dry.elf
	$(AARCH64_OBJCOPY) -O binary $< $@
	python3 -c 'import pathlib; p=pathlib.Path("$@"); b=p.read_bytes(); p.write_bytes(b+bytes((-len(b))%4))'
	test "$$(wc -c < $@)" -le 65536
$(O)/host-test: $(SRC) $(HDR) | $(O)
	$(HOST_CC) -O2 -std=c11 -Wall -Wextra -Werror $(SRC) -o $@
check: $(O)/host-test $(O)/main528-dry.bin
	$(O)/host-test
clean:
	rm -rf $(O)
