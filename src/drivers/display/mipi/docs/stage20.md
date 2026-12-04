# Stage 20 — first hardware snapshot procedure

The exact GitHub diag/code472.S blob 05b9f3af5f81bed9f4188ffbad9864782a4360ea was built locally with clang, ld.lld, llvm-objcopy. ELF64 AArch64, entry 0, zero relocation entries; raw BIN 496 bytes; SHA256 dc4ba6eec54e271c71c453de4781ac91b53e1e186d2c6b607938965b44b0d1fc. Full repository checkout still blocked by DNS. No actual boot_merger output or hardware run in this environment.

From the MIPI repository root, with the original DDR repository next to it:
```sh
make -C diag code472
python3 diag/pack_code472.py --rkbin ../RK3588_BareMetal/reference/rkbin --payload diag/build/code472.bin --out diag/build/mipi-diag-RAM-ONLY.bin
```
The packer refuses overwrites; choose a fresh output directory if needed. Check loader output. Open the existing working UART2 serial connection with the same baud as prior DDR tests; verify board in MaskROM using rkdeveloptool ld. Then only use sudo rkdeveloptool db diag/build/mipi-diag-RAM-ONLY.bin. Never flash or use ul. Payload parks in WFE; USB disappearing can be expected. Capture full UART from PC marker through END, or last partial line on timeout. Reboot to recover.

Offline: python3 diag/decode_snapshot.py uart.log. The decoder checks completeness and duplicate register lines, computes integral-Hz PLL rates and lists DSI0/1 blockers. Synthetic complete/partial/duplicate/missing/domain-off cases tested locally. Output is not permission to access display MMIO. No changes to original DDR repo. Use known-good original DDR initialization for this separate test, not experimental DDR images. Panel model, timings and wiring remain unverified.
