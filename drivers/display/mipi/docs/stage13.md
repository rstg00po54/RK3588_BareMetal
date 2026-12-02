# Stage 13: stackless CODE472 diagnostic

Read-only inspection of rstg00po54/RK3588_BareMetal main:
- boot/usb472.S blob 2821f395da0ba1ba6c10b6733571e98a98496a9d: position-independent CODE472, UART2 0xfeb50000 inherited from DDR firmware, no stack.
- Makefile: payload linked at zero, extracted .text, original rkbin boot_merger, original CODE471 DDR v1.18 LP4 1848MHz retained, replacement CODE472 and FlashBoot. RAM-only db path, never ul/flash.
- reference/rkbin/RKBOOT/RK3588MINIALL.ini: RK3588, version 1.11, CODE471 original DDR file, CODE472 original usbplug, FlashData same DDR file.

No changes were made to the DDR project. New diag/code472.S uses the same entry and UART contract. Prints actual PC, EL and 19 individual CRU/PMU registers (address before read). No display writes, no stack, no fixed load address, no exception vector installation, no USB continuation. Parks in WFE. A nonresponding bus or exception may stop the diagnostic; address printed immediately before a read helps localize it. UART polling is bounded only if the bus responds. Existing loader must configure UART and appropriate memory mappings/permissions. No hardware validation.

Local build of the exact assembly text: clang --target=aarch64-none-elf, ld.lld -Ttext=0 --entry=_start, llvm-objcopy -O binary -j .text. 424-byte payload, ELF64 AArch64 executable, entry 0, no relocation entries. No actual boot_merger output tested here.

Build: make -C diag code472
Pack from MIPI repo root with original repository available next to it:
python3 diag/pack_code472.py --rkbin ../RK3588_BareMetal/reference/rkbin --payload diag/build/code472.bin --out diag/build/mipi-diag-RAM-ONLY.bin

Review paths and loader contents before execution. Use rkdeveloptool db only, not ul, wl, or flash tools. This is a terminal serial diagnostic, not a continuing USB loader; loss of USB enumeration after db can be expected. Power cycle to return to normal boot. Do not run on an actively owned display. The existing fixed-address diag remains separate. Cross-check DSI2 register offsets/fields from vendor dw_mipi_dsi2.c lines 34-155: current command/video descriptors match the listed addresses, mode flags and RGB888 code; full initialization order and board-specific setup still need hardware verification.
