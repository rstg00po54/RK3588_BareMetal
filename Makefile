CROSS_COMPILE ?= aarch64-linux-gnu-
OUT := out
RKBIN := reference/rkbin
DDR := bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin
PAYLOAD := $(OUT)/usb472.bin
LOADER := $(OUT)/rk3588-baremetal-ram-only.bin
.PHONY: all pack clean
all: $(PAYLOAD)
$(OUT):
	mkdir -p $@
$(OUT)/usb472.o: boot/usb472.S | $(OUT)
	$(CROSS_COMPILE)gcc -c -ffreestanding -o $@ $<
$(OUT)/usb472.elf: $(OUT)/usb472.o
	$(CROSS_COMPILE)ld -Ttext=0 --entry=_start -o $@ $<
$(PAYLOAD): $(OUT)/usb472.elf
	$(CROSS_COMPILE)objcopy -O binary -j .text $< $@
pack: $(LOADER)
$(LOADER): $(PAYLOAD) $(RKBIN)/RKBOOT/RK3588MINIALL.ini $(RKBIN)/$(DDR)
	# Reuse vendor format/flags; both CODE472 and unused FlashBoot point to our payload.
	sed -e 's@^Path1=bin/rk35/rk3588_usbplug_v1.11.bin.*@Path1=../../out/usb472.bin@' -e 's@^FlashBoot=.*@FlashBoot=../../out/usb472.bin@' -e 's@^PATH=.*@PATH=../../out/rk3588-baremetal-ram-only.bin@' $(RKBIN)/RKBOOT/RK3588MINIALL.ini > $(OUT)/ram-only.ini
	cd $(RKBIN) && ./tools/boot_merger ../../out/ram-only.ini
	test -s $@
	@echo 'RAM ONLY: use rkdeveloptool db; NEVER use this image with ul or flash commands.'
clean:
	rm -rf $(OUT)

# MIPI 独立模块：保持原有 DDR / USB 构建目标不变。
MIPI_DIR := drivers/display/mipi
.PHONY: mipi-build mipi-test mipi-c-draw mipi-clean
mipi-build:
	$(MAKE) -C $(MIPI_DIR) all CROSS_COMPILE=$(CROSS_COMPILE)
mipi-test:
	$(MAKE) -C $(MIPI_DIR) test
mipi-c-draw:
	$(MAKE) -C $(MIPI_DIR)/diag code472-c-draw CROSS_COMPILE=$(CROSS_COMPILE)
mipi-clean:
	$(MAKE) -C $(MIPI_DIR) clean
	$(MAKE) -C $(MIPI_DIR)/diag clean

# 自研 DDR1848 的统一构建入口（RAM-only）。
.PHONY: ddr1848 ddr1848-handoff ddr1848-usbplug ddr1848-sram-probe
ddr1848:
	CROSS_COMPILE=$(CROSS_COMPILE) sh tools/build-ddr1848-physical.sh
ddr1848-handoff:
	CROSS_COMPILE=$(CROSS_COMPILE) sh tools/build-ddr1848-handoff.sh
ddr1848-usbplug:
	CROSS_COMPILE=$(CROSS_COMPILE) sh tools/build-ddr1848-vendor-usbplug.sh
ddr1848-sram-probe:
	CROSS_COMPILE=$(CROSS_COMPILE) sh tools/build-ddr1848-sram-probe.sh

# 历史阶段实验：版本可选 v02 至 v09，仅供 RAM-only 回归。
LEGACY_VERSION ?= v09
LEGACY_VERSIONS := v02 v03 v04 v05 v06 v07 v08 v09
.PHONY: legacy-build legacy-pack
legacy-build legacy-pack:
	@test -n "$(filter $(LEGACY_VERSION),$(LEGACY_VERSIONS))" -a "$(words $(LEGACY_VERSION))" = 1
	$(MAKE) -f boot/legacy/$(LEGACY_VERSION).mk $(if $(filter legacy-pack,$@),pack,all) CROSS_COMPILE=$(CROSS_COMPILE)
