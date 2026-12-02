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
	CROSS_COMPILE=$(CROSS_COMPILE) sh archive/build/build-ddr1848-physical.sh
ddr1848-handoff:
	CROSS_COMPILE=$(CROSS_COMPILE) sh archive/build/build-ddr1848-handoff.sh
ddr1848-usbplug:
	CROSS_COMPILE=$(CROSS_COMPILE) sh archive/build/build-ddr1848-vendor-usbplug.sh
ddr1848-sram-probe:
	CROSS_COMPILE=$(CROSS_COMPILE) sh archive/build/build-ddr1848-sram-probe.sh

# SRAM USB Monitor 与通用应用。
.PHONY: sram sram-pack sram-app sram-probes
sram:
	$(MAKE) -f boot/sram.mk all CROSS_COMPILE=$(CROSS_COMPILE)
sram-pack:
	$(MAKE) -f boot/sram.mk pack CROSS_COMPILE=$(CROSS_COMPILE)
sram-app:
	$(MAKE) -f boot/sram-app.mk all CROSS_COMPILE=$(CROSS_COMPILE)
sram-probes:
	$(MAKE) -f boot/sram-app.mk probes CROSS_COMPILE=$(CROSS_COMPILE)

# 自研 CODE472：低速 eMMC 只读识别，独立于正式 USBPlug。
.PHONY: ddr1848-emmc emmc-model
ddr1848-emmc:
	CROSS_COMPILE=$(CROSS_COMPILE) sh archive/build/build-ddr1848-emmc.sh
emmc-model:
	sh tools/test-emmc-model.sh

# DDR 常驻 Loader 及独立应用。
.PHONY: resident-loader resident-hot apps
resident-loader:
	CROSS_COMPILE=$(CROSS_COMPILE) sh archive/build/build-ddr1848-self-usbplug-emmc.sh
resident-hot:
	HOT_ONLY=1 CROSS_COMPILE=$(CROSS_COMPILE) sh archive/build/build-ddr1848-self-usbplug-emmc.sh
apps:
	CROSS_COMPILE=$(CROSS_COMPILE) sh archive/build/build-ddr-apps.sh
