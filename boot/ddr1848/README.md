# DDR1848 physical bring-up

## Verified board baseline

RK3588S, LPDDR4X, four 16-bit single-rank channels, 4 GiB geometry, target F0 1848 MHz. Test results supplied by the board operator on 2026-12-01.

- V5: three rounds of 112 disjoint 4 KiB pages across 32 MiB–3.5 GiB; DDR instruction fetch and stack passed.
- V6: independently linked GCC C stage, initialized data, BSS and DDR stack passed.
- ROM return: stock CODE472 reference ran after self DDR CODE471, with all 26 sampled firewall/map registers matching the stock DDR reference.
- Integration image (commit 761c12ef4780d991d98fb7c32038e1ca807bacb9): CODE471 raw size 65168 bytes; stock USBPlug v1.11 returned the same RCI, RFI and RCB results as stock DDR + stock USBPlug. RFI reported Samsung eMMC, 61472768 sectors. RCB reported 3F 07 00 00 00 00 00 00.

These are board-specific observations, not qualification of all memory, frequency measurement, long-term stability, other boards, security policy or storage writes. The observed successful USBPlug is still the stock binary.

## Build

From repository root, with GNU AArch64 cross tools and the existing reference/rkbin packer:

    sh tools/build-ddr1848-physical.sh
    sh tools/build-ddr1848-handoff.sh
    sh tools/build-ddr1848-vendor-usbplug.sh

Core C sources are tracked under core/; the external V36 archive is no longer required for these builds.

## Test

Use fresh MaskROM power cycle for each RAM-only db test. Never flash these diagnostic loaders. The default diagnostic deliberately restores cold DSU state before halting; the explicit ROM-return variant retains the board-observed stock policy after comparing its register values.

The next independent milestone is a DDR-resident self-written CODE472 USB monitor, reusing the previous SRAM USB driver where practical and keeping the USB connection alive between returning application runs. No claim of reset-free MaskROM takeover has been established.
