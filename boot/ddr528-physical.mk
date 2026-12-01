# Experimental fixed-board physical candidate. Default locked, no flash target.
DIRECT ?= 0
ifeq ($(DIRECT),1)
O := out/ddr528-direct
DIRECT_CPPFLAGS := -DDDR528_DIRECT_DB
DIRECT_LDFLAGS := --defsym=ddr528_load_base=0xff001000
else ifeq ($(DIRECT),0)
O := out/ddr528-physical
else
$(error DIRECT must be 0 or 1)
endif
VENDOR_PHYSICAL ?= 0
ifeq ($(VENDOR_PHYSICAL),1)
ifneq ($(DIRECT),1)
$(error VENDOR_PHYSICAL requires DIRECT=1)
endif
O := out/ddr528-vendor-direct
VARIANT_CPPFLAGS := -DDDR528_VENDOR_PHYSICAL
else ifneq ($(VENDOR_PHYSICAL),0)
$(error VENDOR_PHYSICAL must be 0 or 1)
endif
D := boot/ddr_cold
A := boot/sram_app
CROSS_COMPILE ?= aarch64-linux-gnu-
AARCH64_CC ?= $(CROSS_COMPILE)gcc
AARCH64_LD ?= $(CROSS_COMPILE)ld
AARCH64_OBJCOPY ?= $(CROSS_COMPILE)objcopy
NAMES := first528 probe528 second528 second528_plan ctl528 phy528 dfi_fragments freq528 ca_scan train528 train528_mode8 lp4x_geometry post528_50bc post528_recovered post528_scheduler posttrain post528_walk post528_late_channel post528_scan_boundary post528_scan_score post528_scan_sweep map528 post528_finalize post528_late main528_flow main528_access cold528_guard post528_dsu_prelude post528_phase_mem post528_range
OBJS := $(addprefix $(O)/,$(addsuffix .o,$(NAMES))) $(O)/entry.o $(O)/physical.o $(O)/memops.o
HDR := $(wildcard $(D)/*.h) $(D)/main528_access_table.inc
CFLAGS := -Os -std=c11 -Wall -Wextra -Werror -ffreestanding -fno-pie -fno-builtin -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only -mstrict-align -fstack-usage
.PHONY: all clean FORCE check-late-retain check-bypass check-range check-record direct-pack
HOST_CC ?= cc
all: $(O)/physical.bin
$(O):
	mkdir -p $@
$(O)/%.o: $(D)/%.c $(HDR) | $(O)
	$(AARCH64_CC) $(CFLAGS) $(VARIANT_CPPFLAGS) -c $< -o $@
$(O)/entry.o: $(A)/main528_physical_entry.S | $(O)
	$(AARCH64_CC) $(DIRECT_CPPFLAGS) -c $< -o $@
$(O)/physical.o: $(A)/main528_physical.c $(HDR) FORCE | $(O)
	$(AARCH64_CC) $(CFLAGS) $(DIRECT_CPPFLAGS) $(VARIANT_CPPFLAGS) $(LIVE_CPPFLAGS) -c $< -o $@
$(O)/memops.o: $(A)/ddr_memops.c | $(O)
	$(AARCH64_CC) $(CFLAGS) -c $< -o $@
$(O)/physical.elf: $(OBJS) boot/sram/physical528-link.ld
	$(AARCH64_LD) --no-undefined $(DIRECT_LDFLAGS) -T boot/sram/physical528-link.ld -Map=$(O)/physical.map -o $@ $(OBJS)
$(O)/physical.bin: $(O)/physical.elf
	$(AARCH64_OBJCOPY) -O binary $< $@
	python3 -c 'import pathlib; p=pathlib.Path("$@"); b=p.read_bytes(); p.write_bytes(b+bytes((-len(b))%4))'
	test "$$(wc -c < $@)" -le 65536
$(O)/test-late-retain: $(D)/post528_late_channel.c $(D)/test_post528_late_retain.c $(HDR) | $(O)
	$(HOST_CC) -O2 -std=c11 -Wall -Wextra -Werror $(filter %.c,$^) -o $@
check-late-retain: $(O)/test-late-retain
	$(O)/test-late-retain
$(O)/test-bypass: $(D)/main528_flow.c $(D)/test_main528_bypass.c $(HDR) | $(O)
	$(HOST_CC) -O2 -std=c11 -Wall -Wextra -Werror $(filter %.c,$^) -o $@
check-bypass: $(O)/test-bypass
	$(O)/test-bypass
$(O)/test-range: $(D)/post528_range.c $(D)/test_post528_range.c $(HDR) | $(O)
	$(HOST_CC) -O2 -std=c11 -Wall -Wextra -Werror $(filter %.c,$^) -o $@
check-range: $(O)/test-range
	$(O)/test-range
$(O)/test-record: $(D)/post528_record.c $(D)/post528_handoff.c $(D)/test_post528_record.c $(HDR) | $(O)
	$(HOST_CC) -O2 -std=c11 -Wall -Wextra -Werror $(filter %.c,$^) -o $@
check-record: $(O)/test-record
	$(O)/test-record
ifeq ($(DIRECT),1)
direct-pack: $(O)/physical.bin
	python3 tools/pack-ddr528-direct.py $(O)/physical.bin $(O)/rk3588-ddr528-direct.bin
else
direct-pack:
	@echo 'Use DIRECT=1 direct-pack'; exit 1
endif
clean:
	rm -rf $(O)
