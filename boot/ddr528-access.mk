# Host access-policy regression and read-only EL3 preflight. No loader target.
O := out/ddr528-access
D := boot/ddr_cold
A := boot/sram_app
HOST_CC ?= cc
AARCH64_CC ?= clang --target=aarch64-none-elf
AARCH64_LD ?= ld.lld
AARCH64_OBJCOPY ?= llvm-objcopy
NAMES := first528 probe528 second528 second528_plan ctl528 phy528 dfi_fragments freq528 ca_scan train528 train528_mode8 lp4x_geometry post528_50bc post528_recovered post528_scheduler posttrain post528_walk post528_late_channel post528_scan_boundary post528_scan_score post528_scan_sweep map528 post528_finalize post528_late main528_flow main528_access test_main528_access_flow
SRC := $(addprefix $(D)/,$(addsuffix .c,$(NAMES)))
HDR := $(wildcard $(D)/*.h) $(D)/main528_access_table.inc
CFLAGS := -Os -std=c11 -Wall -Wextra -Werror -ffreestanding -fpie -fno-builtin -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only -mstrict-align -fstack-usage
.PHONY: all check clean
all: $(O)/preflight.bin
$(O):
	mkdir -p $@
$(O)/host-flow: $(SRC) $(HDR) | $(O)
	$(HOST_CC) -O2 -std=c11 -Wall -Wextra -Werror $(SRC) -o $@
$(O)/host-policy: $(D)/main528_access.c $(D)/test_main528_access.c $(HDR) | $(O)
	$(HOST_CC) -O2 -std=c11 -Wall -Wextra -Werror $(filter %.c,$^) -o $@
$(O)/access.o: $(D)/main528_access.c $(HDR) | $(O)
	$(AARCH64_CC) $(CFLAGS) -c $< -o $@
$(O)/preflight.o: $(A)/main528_physical_preflight.c $(HDR) | $(O)
	$(AARCH64_CC) $(CFLAGS) -c $< -o $@
$(O)/guard.o: $(D)/cold528_guard.c $(HDR) | $(O)
	$(AARCH64_CC) $(CFLAGS) -c $< -o $@
$(O)/entry.o: $(A)/main528_preflight_entry.S | $(O)
	$(AARCH64_CC) -c $< -o $@
$(O)/memops.o: $(A)/ddr_memops.c | $(O)
	$(AARCH64_CC) $(CFLAGS) -c $< -o $@
$(O)/preflight.elf: $(O)/entry.o $(O)/preflight.o $(O)/guard.o $(O)/memops.o boot/sram/link.ld
	$(AARCH64_LD) --no-undefined -T boot/sram/link.ld -Map=$(O)/preflight.map -o $@ $(filter %.o,$^)
$(O)/preflight.bin: $(O)/preflight.elf
	$(AARCH64_OBJCOPY) -O binary $< $@
	python3 -c 'import pathlib; p=pathlib.Path("$@"); b=p.read_bytes(); p.write_bytes(b+bytes((-len(b))%4))'
	test "$$(wc -c < $@)" -le 65536
check: $(O)/host-flow $(O)/host-policy $(O)/access.o $(O)/preflight.bin
	$(O)/host-flow
	$(O)/host-policy
clean:
	rm -rf $(O)
