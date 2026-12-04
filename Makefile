CROSS_COMPILE ?= aarch64-linux-gnu-
.PHONY: all clean
all:
	cmake -S . -B build -DCROSS_COMPILE=$(CROSS_COMPILE)
	cmake --build build -j
clean:
	rm -rf build out

# MIPI 独立模块：保持原有 DDR / USB 构建目标不变。
MIPI_DIR := src/drivers/display/mipi
.PHONY: mipi-build mipi-test mipi-app mipi-clean
mipi-build:
	$(MAKE) -C $(MIPI_DIR) all CROSS_COMPILE=$(CROSS_COMPILE)
mipi-test:
	$(MAKE) -C $(MIPI_DIR) test
mipi-app:
	cmake -S . -B build -DCROSS_COMPILE=$(CROSS_COMPILE)
	cmake --build build --target mipi-app -j
mipi-clean:
	$(MAKE) -C $(MIPI_DIR) clean

# 正式构建统一使用 DDR 常驻 OS；旧实验请检出归档基线。
.PHONY: ddr1848 resident-loader resident-hot apps emmc-model
ddr1848:
	cmake --preset ddr
	cmake --build build/preset-ddr --target loader-firmware -j
resident-loader:
	cmake --preset ddr-single
	cmake --build build/preset-ddr-single -j
resident-hot:
	cmake --preset ddr
	cmake --build build/preset-ddr --target os-firmware -j
apps:
	cmake -S . -B build -DCROSS_COMPILE=$(CROSS_COMPILE)
	cmake --build build -j
emmc-model:
	sh tools/test-emmc-model.sh
