CROSS_COMPILE ?= aarch64-linux-gnu-
CC = $(CROSS_COMPILE)gcc
LD = $(CROSS_COMPILE)ld
OBJCOPY = $(CROSS_COMPILE)objcopy
CFLAGS = -std=c11 -Wall -Wextra -Werror -ffreestanding -fno-builtin -fno-stack-protector -fno-pie -fno-pic -fno-asynchronous-unwind-tables -fno-unwind-tables -mgeneral-regs-only -O2
.PHONY: all clean code472 code472-pmu code472-probe code472-pll code472-lane code472-host code472-tx code472-panel-gpio code472-panel-init code472-panel-read code472-video code472-colorbar code472-backlight-diag code472-ipi code472-half code472-fb code472-fb-route code472-fb-axi code472-fb-bus code472-fb-window code472-pwm-output code472-stop code472-c-draw
all:
	@test -n "$(LOAD_ADDR)" -a -n "$(UART_BASE)" || { echo "Set verified LOAD_ADDR and UART_BASE explicitly"; exit 1; }
	mkdir -p build
	$(CC) -c start.S -o build/start.o
	$(CC) $(CFLAGS) -DDIAG_UART_BASE=$(UART_BASE) -c diag.c -o build/diag.o
	$(LD) --defsym=LOAD_ADDR=$(LOAD_ADDR) -T link.ld build/start.o build/diag.o -o build/diag.elf
	$(OBJCOPY) -O binary build/diag.elf build/diag.bin
code472:
	mkdir -p build
	$(CC) -c code472.S -o build/code472.o
	$(LD) -Ttext=0 --entry=_start build/code472.o -o build/code472.elf
	$(OBJCOPY) -O binary -j .text build/code472.elf build/code472.bin
code472-pmu:
	mkdir -p build/pmu
	$(CC) -DMIPI_PMU_TEST -c code472.S -o build/pmu/code472.o
	$(LD) -Ttext=0 --entry=_start build/pmu/code472.o -o build/pmu/code472.elf
	$(OBJCOPY) -O binary -j .text build/pmu/code472.elf build/pmu/code472.bin
code472-probe:
	mkdir -p build/probe
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -c code472.S -o build/probe/code472.o
	$(LD) -Ttext=0 --entry=_start build/probe/code472.o -o build/probe/code472.elf
	$(OBJCOPY) -O binary -j .text build/probe/code472.elf build/probe/code472.bin
code472-pll:
	mkdir -p build/pll
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -c code472.S -o build/pll/code472.o
	$(LD) -Ttext=0 --entry=_start build/pll/code472.o -o build/pll/code472.elf
	$(OBJCOPY) -O binary -j .text build/pll/code472.elf build/pll/code472.bin
code472-lane:
	mkdir -p build/lane
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -c code472.S -o build/lane/code472.o
	$(LD) -Ttext=0 --entry=_start build/lane/code472.o -o build/lane/code472.elf
	$(OBJCOPY) -O binary -j .text build/lane/code472.elf build/lane/code472.bin
code472-host:
	mkdir -p build/host
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -c code472.S -o build/host/code472.o
	$(LD) -Ttext=0 --entry=_start build/host/code472.o -o build/host/code472.elf
	$(OBJCOPY) -O binary -j .text build/host/code472.elf build/host/code472.bin
code472-tx:
	mkdir -p build/tx
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_TX_TEST -c code472.S -o build/tx/code472.o
	$(LD) -Ttext=0 --entry=_start build/tx/code472.o -o build/tx/code472.elf
	$(OBJCOPY) -O binary -j .text build/tx/code472.elf build/tx/code472.bin
code472-panel-gpio:
	mkdir -p build/panel-gpio
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PANEL_GPIO_TEST -c code472.S -o build/panel-gpio/code472.o
	$(LD) -Ttext=0 --entry=_start build/panel-gpio/code472.o -o build/panel-gpio/code472.elf
	$(OBJCOPY) -O binary -j .text build/panel-gpio/code472.elf build/panel-gpio/code472.bin
code472-panel-init:
	mkdir -p build/panel-init
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -c code472.S -o build/panel-init/code472.o
	$(LD) -Ttext=0 --entry=_start build/panel-init/code472.o -o build/panel-init/code472.elf
	$(OBJCOPY) -O binary -j .text build/panel-init/code472.elf build/panel-init/code472.bin
code472-panel-read:
	mkdir -p build/panel-read
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -c code472.S -o build/panel-read/code472.o
	$(LD) -Ttext=0 --entry=_start build/panel-read/code472.o -o build/panel-read/code472.elf
	$(OBJCOPY) -O binary -j .text build/panel-read/code472.elf build/panel-read/code472.bin
code472-video:
	mkdir -p build/video
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -c code472.S -o build/video/code472.o
	$(LD) -Ttext=0 --entry=_start build/video/code472.o -o build/video/code472.elf
	$(OBJCOPY) -O binary -j .text build/video/code472.elf build/video/code472.bin
code472-colorbar:
	mkdir -p build/colorbar
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_BACKLIGHT_TEST -c code472.S -o build/colorbar/code472.o
	$(LD) -Ttext=0 --entry=_start build/colorbar/code472.o -o build/colorbar/code472.elf
	$(OBJCOPY) -O binary -j .text build/colorbar/code472.elf build/colorbar/code472.bin
code472-backlight-diag:
	mkdir -p build/backlight-diag
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_BACKLIGHT_TEST -DMIPI_BACKLIGHT_DIAG -c code472.S -o build/backlight-diag/code472.o
	$(LD) -Ttext=0 --entry=_start build/backlight-diag/code472.o -o build/backlight-diag/code472.elf
	$(OBJCOPY) -O binary -j .text build/backlight-diag/code472.elf build/backlight-diag/code472.bin
code472-ipi:
	mkdir -p build/ipi
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_IPI_TEST -c code472.S -o build/ipi/code472.o
	$(LD) -Ttext=0 --entry=_start build/ipi/code472.o -o build/ipi/code472.elf
	$(OBJCOPY) -O binary -j .text build/ipi/code472.elf build/ipi/code472.bin

code472-half:
	mkdir -p build/half
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_IPI_TEST -DMIPI_HALF_TEST -c code472.S -o build/half/code472.o
	$(LD) -Ttext=0 --entry=_start build/half/code472.o -o build/half/code472.elf
	$(OBJCOPY) -O binary -j .text build/half/code472.elf build/half/code472.bin

code472-fb:
	mkdir -p build/fb
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_IPI_TEST -DMIPI_FB_TEST -c code472.S -o build/fb/code472.o
	$(LD) -Ttext=0 --entry=_start build/fb/code472.o -o build/fb/code472.elf
	$(OBJCOPY) -O binary -j .text build/fb/code472.elf build/fb/code472.bin

code472-fb-route:
	mkdir -p build/fb-route
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_IPI_TEST -DMIPI_FB_TEST -DMIPI_FB_ROUTE_TEST -c code472.S -o build/fb-route/code472.o
	$(LD) -Ttext=0 --entry=_start build/fb-route/code472.o -o build/fb-route/code472.elf
	$(OBJCOPY) -O binary -j .text build/fb-route/code472.elf build/fb-route/code472.bin

code472-fb-axi:
	mkdir -p build/fb-axi
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_IPI_TEST -DMIPI_FB_TEST -DMIPI_FB_ROUTE_TEST -DMIPI_FB_AXI_TEST -c code472.S -o build/fb-axi/code472.o
	$(LD) -Ttext=0 --entry=_start build/fb-axi/code472.o -o build/fb-axi/code472.elf
	$(OBJCOPY) -O binary -j .text build/fb-axi/code472.elf build/fb-axi/code472.bin

code472-fb-bus:
	mkdir -p build/fb-bus
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_IPI_TEST -DMIPI_FB_TEST -DMIPI_FB_ROUTE_TEST -DMIPI_FB_AXI_TEST -DMIPI_FB_BUS_TEST -c code472.S -o build/fb-bus/code472.o
	$(LD) -Ttext=0 --entry=_start build/fb-bus/code472.o -o build/fb-bus/code472.elf
	$(OBJCOPY) -O binary -j .text build/fb-bus/code472.elf build/fb-bus/code472.bin

code472-fb-window:
	mkdir -p build/fb-window
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_IPI_TEST -DMIPI_FB_TEST -DMIPI_FB_ROUTE_TEST -DMIPI_FB_AXI_TEST -DMIPI_FB_BUS_TEST -DMIPI_FB_WINDOW_TEST -c code472.S -o build/fb-window/code472.o
	$(LD) -Ttext=0 --entry=_start build/fb-window/code472.o -o build/fb-window/code472.elf
	$(OBJCOPY) -O binary -j .text build/fb-window/code472.elf build/fb-window/code472.bin

code472-pwm-output:
	mkdir -p build/pwm-output
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_IPI_TEST -DMIPI_PWM_OUTPUT_TEST -c code472.S -o build/pwm-output/code472.o
	$(LD) -Ttext=0 --entry=_start build/pwm-output/code472.o -o build/pwm-output/code472.elf
	$(OBJCOPY) -O binary -j .text build/pwm-output/code472.elf build/pwm-output/code472.bin

code472-stop:
	mkdir -p build/stop
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_IPI_TEST -DMIPI_PWM_OUTPUT_TEST -DMIPI_ORDERED_STOP_TEST -c code472.S -o build/stop/code472.o
	$(LD) -Ttext=0 --entry=_start build/stop/code472.o -o build/stop/code472.elf
	$(OBJCOPY) -O binary -j .text build/stop/code472.elf build/stop/code472.bin

code472-c-draw:
	mkdir -p build/c-draw
	$(CC) -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_IPI_TEST -DMIPI_FB_TEST -DMIPI_FB_ROUTE_TEST -DMIPI_FB_AXI_TEST -DMIPI_FB_BUS_TEST -DMIPI_FB_WINDOW_TEST -DMIPI_ORDERED_STOP_TEST -DMIPI_C_DRAW_TEST -c code472.S -o build/c-draw/code472.o
	$(CC) $(CFLAGS) -ffixed-x18 -fno-tree-loop-distribute-patterns -I../include -c ../src/fb_draw.c -o build/c-draw/fb_draw.o
	$(CC) $(CFLAGS) -ffixed-x18 -I../include -c fb_demo.c -o build/c-draw/fb_demo.o
	$(LD) -T code472_c.ld build/c-draw/code472.o build/c-draw/fb_draw.o build/c-draw/fb_demo.o -o build/c-draw/code472.elf
	$(OBJCOPY) -O binary -j .text build/c-draw/code472.elf build/c-draw/code472.bin

clean:
	rm -rf build
