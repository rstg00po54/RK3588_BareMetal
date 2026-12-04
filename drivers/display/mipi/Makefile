CROSS_COMPILE ?= aarch64-linux-gnu-
CC = $(CROSS_COMPILE)gcc
HOSTCC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -Werror -ffreestanding -fno-builtin -O2 -Iinclude
.PHONY: all clean test
all: build/dsi_probe.o build/dsi2_core.o build/dcphy.o build/dcphy_tx.o build/dsi2_uboot_plan.o build/dsi2_host.o build/rk3588_display_platform.o build/vop2_video_plan.o build/esmart0.o build/display_pipeline.o build/display_mmio.o build/aarch64_runtime.o build/vop_pmu.o build/display_cru.o build/display_pll_grf.o build/rk3588_board.o build/vop_mmu.o build/fb_draw.o build/pwm_backlight.o
build/%.o: src/%.c $(wildcard include/*.h)
	mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@
test: build/test_dsi2 build/test_dcphy build/test_dcphy_tx build/test_dsi2_uboot_plan build/test_dsi2_host build/test_display_platform build/test_vop2_video_plan build/test_esmart0 build/test_display_pipeline build/test_vop_pmu build/test_display_cru build/test_display_pll_grf build/test_rk3588_board build/test_vop_mmu build/test_fb_draw
	./build/test_dsi2
	./build/test_dcphy
	./build/test_dcphy_tx
	./build/test_dsi2_uboot_plan
	./build/test_dsi2_host
	./build/test_display_platform
	./build/test_vop2_video_plan
	./build/test_esmart0
	./build/test_display_pipeline
	./build/test_vop_pmu
	./build/test_display_cru
	./build/test_display_pll_grf
	./build/test_rk3588_board
	./build/test_vop_mmu
	./build/test_fb_draw
build/test_dsi2: src/dsi2_core.c tests/test_dsi2.c include/rk3588_display.h include/dsi2_core.h
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude src/dsi2_core.c tests/test_dsi2.c -o $@
build/test_dcphy: src/dcphy.c tests/test_dcphy.c include/dcphy.h
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude src/dcphy.c tests/test_dcphy.c -o $@
build/test_dcphy_tx: src/dcphy.c src/dcphy_tx.c tests/test_dcphy_tx.c include/dcphy.h include/dcphy_tx.h
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude src/dcphy.c src/dcphy_tx.c tests/test_dcphy_tx.c -o $@
build/test_dsi2_uboot_plan: src/dsi2_uboot_plan.c tests/test_dsi2_uboot_plan.c include/dsi2_uboot_plan.h
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
build/test_dsi2_host: src/dsi2_host.c src/dsi2_uboot_plan.c src/dsi2_core.c tests/test_dsi2_host.c $(wildcard include/*.h)
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
build/test_display_platform: src/rk3588_display_platform.c tests/test_display_platform.c include/rk3588_display_platform.h
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
build/test_vop2_video_plan: src/vop2_video_plan.c tests/test_vop2_video_plan.c include/vop2_video_plan.h
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
build/test_esmart0: src/esmart0.c tests/test_esmart0.c include/esmart0.h include/vop2_video_plan.h
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
build/test_display_pipeline: src/display_pipeline.c src/esmart0.c src/vop2_video_plan.c src/dsi2_host.c src/dsi2_uboot_plan.c src/dsi2_core.c tests/test_display_pipeline.c $(wildcard include/*.h)
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
build/test_vop_pmu: src/vop_pmu.c tests/test_vop_pmu.c include/vop_pmu.h
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
build/test_display_cru: src/display_cru.c tests/test_display_cru.c include/display_cru.h include/rk3588_display_platform.h
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
build/test_display_pll_grf: src/display_pll_grf.c tests/test_display_pll_grf.c $(wildcard include/*.h)
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
build/test_rk3588_board: $(filter-out src/aarch64_runtime.c src/pwm_backlight.c,$(wildcard src/*.c)) tests/test_rk3588_board.c $(wildcard include/*.h)
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
build/test_vop_mmu: src/vop_mmu.c tests/test_vop_mmu.c $(wildcard include/*.h)
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
build/test_fb_draw: src/fb_draw.c tests/test_fb_draw.c include/fb_draw.h
	mkdir -p build
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
clean:
	rm -rf build
