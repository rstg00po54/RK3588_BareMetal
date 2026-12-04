# Stage 16: read-only PLL rates and display GRF

Source: Rockchip U-Boot next-dev clk_rk3588.c blob aa2e50bf19b6e04212fcc73411bd29e1de9e2d8f (PLL descriptors), clk_pll.c blob 5c3ce87a21fde6b016b6428636dbb8f0f13480e8 (M/P/S/K fields, mode and lock), dw_mipi_dsi2.c blob 233725b5c7ecffdec517880f8883a464c2345843 (GRF fields), samsung_mipi_dcphy.c blob c763d82f3a794ca11c0a9b8b6ae3e448a1600ec2 (CPHY mode bit). GRF bases cross-checked in Linux rk3588-base.dtsi.

Read MODE_CON0=0xfd7c0280 and CON0/1/2/6 for each of GPLL/CPLL/V0PLL/AUPLL. Use signed 16-bit K, 24MHz reference, 64-bit rational arithmetic. Only normal mode, power up, locked, integral-Hz rates are usable; bypass and fractional non-integral-Hz rates are intentionally excluded rather than rounded into exact-divider selection. SPLL left zero until independently verified. Caller must ensure stable PLL registers throughout read; no concurrency support or PLL writes.

GRF DPHY selects mode bit0=0 with high-word mask at fd5e8000/fd5ec000. RGB888 depth5/format0 at fd5a4000+4*port, mask 0xff, preserves other fields. Readback required. Only authorized powered GRF APB access. The DPHY mode clear is an explicit defensive selection (U-Boot relies on initial default for DPHY). Does not configure panel GPIO, voltage, clocks or other GRF control fields.

Local new module test passed with cc -std=c11 -Wall -Wextra -Werror -fsanitize=undefined using an equivalent minimal declaration header for display_cru.h. Cross-compiled same source with clang --target=aarch64-none-elf to ELF64 AArch64 relocatable. Not a full repository build. No hardware test. Synthetic PLL values are test vectors, not measured hardware.

Next: integrate the board adapter and add read-only diagnostic output for actual PLL registers, then check real clock selection before hardware writes.
