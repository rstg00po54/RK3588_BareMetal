# Build both reference and cold comparison from the same snapshot function.
CROSS_COMPILE ?= aarch64-linux-gnu-
AARCH64_CC ?= $(CROSS_COMPILE)gcc
AARCH64_LD ?= $(CROSS_COMPILE)ld
AARCH64_OBJCOPY ?= $(CROSS_COMPILE)objcopy
O := out/ddr528-bus-diag
D := boot/ddr_cold
A := boot/sram_app
RKBIN := reference/rkbin
CFLAGS := -Os -std=c11 -Wall -Wextra -Werror -ffreestanding -fpie -fno-builtin -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only -mstrict-align -fstack-usage
NAMES := first528 ctl528 phy528 dfi_fragments freq528 cold528_guard probe528 train528 ca_scan train528_mode8 lp4x_geometry second528 second528_plan map528 posttrain post528_grf
OBJS := $(addprefix $(O)/,$(addsuffix .o,$(NAMES))) $(O)/entry.o $(O)/live.o $(O)/memops.o
.PHONY: all clean pack pack528 FORCE
all: $(O)/cold.bin $(O)/reference.bin
$(O):
	mkdir -p $@
$(O)/%.o: $(D)/%.c $(wildcard $(D)/*.h) | $(O)
	$(AARCH64_CC) $(CFLAGS) -c $< -o $@
$(O)/entry.o: boot/v02/entry.S | $(O)
	$(AARCH64_CC) -c $< -o $@
$(O)/live.o: $(A)/ddr528_second_live.c $(A)/ddr528_bus_snapshot.h FORCE | $(O)
	$(AARCH64_CC) $(CFLAGS) -Dddr528_live_main=boot_main -Dddr528_live_fatal=boot_fatal -DDDR528_MAP_SMOKE -DDDR528_BUS_DIAG $(LIVE_CPPFLAGS) -c $< -o $@
$(O)/reference.o: $(A)/ddr528_bus_ref.c $(A)/ddr528_bus_snapshot.h | $(O)
	$(AARCH64_CC) $(CFLAGS) -c $< -o $@
$(O)/ref_entry.o: $(A)/ddr528_bus_ref_entry.S | $(O)
	$(AARCH64_CC) -c $< -o $@
$(O)/memops.o: $(A)/ddr_memops.c | $(O)
	$(AARCH64_CC) $(CFLAGS) -c $< -o $@
$(O)/cold.elf: $(OBJS) boot/sram/link.ld
	$(AARCH64_LD) --no-undefined -T boot/sram/link.ld -o $@ $(OBJS)
$(O)/reference.elf: $(O)/ref_entry.o $(O)/reference.o boot/sram/link.ld
	$(AARCH64_LD) --no-undefined -T boot/sram/link.ld -o $@ $(O)/ref_entry.o $(O)/reference.o
$(O)/%.bin: $(O)/%.elf
	$(AARCH64_OBJCOPY) -O binary $< $@
	python3 -c 'import pathlib; p=pathlib.Path("$@"); b=p.read_bytes(); p.write_bytes(b+bytes((-len(b))%4))'
	test "$$(wc -c < $@)" -le 65536
pack: $(O)/reference.bin
	sed -e 's@^Path1=bin/rk35/rk3588_usbplug_v1.11.bin.*@Path1=../../out/ddr528-bus-diag/reference.bin@' -e 's@^FlashBoot=.*@FlashBoot=../../out/ddr528-bus-diag/reference.bin@' -e 's@^PATH=.*@PATH=../../out/ddr528-bus-diag/vendor-ref.bin@' $(RKBIN)/RKBOOT/RK3588MINIALL.ini > $(O)/ref.ini
	rm -f $(O)/vendor-ref.bin
	cd $(RKBIN) && ./tools/boot_merger ../../out/ddr528-bus-diag/ref.ini
	test -s $(O)/vendor-ref.bin
	@echo 'RAM ONLY: db, never flash'
pack528: $(O)/reference.bin
	bash tools/pack-ddr528-reference.sh
clean:
	rm -rf $(O)
