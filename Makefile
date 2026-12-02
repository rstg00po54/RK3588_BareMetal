CROSS_COMPILE ?= aarch64-linux-gnu-
.PHONY: all clean
all:
	cmake -S . -B build -DCROSS_COMPILE=$(CROSS_COMPILE)
	cmake --build build -j
clean:
	rm -rf build out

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
