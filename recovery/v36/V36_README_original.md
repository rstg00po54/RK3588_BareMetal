# RK3588 DDR Recovery V36 — slot-sized Maskrom SRAM test

This is a cumulative V35 source tree plus a separate SRAM-only diagnostic image. No physical board operation, no GitHub mutation, no real DDR initialization. V35's full experimental image remains in `sram/`; its 87,264-byte footprint does not fit a single 64 KiB monitor slot. V36 intentionally removes the physical candidate and generic MMIO dispatcher from the new diagnostic ELF, while preserving the same LPDDR4/4X parameter preflight through a specialized SRAM-only adapter.

## Verified evidence from the board repository

- `boot/sram.mk`: 65,536-byte raw limit; creates a modified RK3588MINIALL.ini and uses `reference/rkbin/tools/boot_merger`.
- `boot/sram/main.c`: SLOT_A=0xff001000, SLOT_B=0xff011000; UART2=0xfeb50000.
- `boot/sram/entry.S`: UART2 M0 pinmux writes, divisor 1, bounded TX polling.
- `boot/sram/link.ld`: 64 KiB slot assertion.
- `tools/code471-usb.py`: supports BOOT/LDR container, preceding UsbHead, exact raw final CODE471 entry, offline --inspect; live tool sends only CODE471, not CODE472. 

These are repository-derived assumptions, not a new measurement of the BootROM load address. A and B images are fixed-address alternatives. Default A corresponds to the known prior entry address. Do not use the wrong slot or try loading into a live monitor. A mismatch parks before SRAM writes or UART output. Use a fresh Maskrom cold entry.

## Reproduce

```sh
./maskrom/build.sh
python3 maskrom/test_slot_model.py
python3 maskrom/test_container.py
./unified/build.sh
python3 test_sram.py
```

`maskrom/build/0xff001000/slot.bin` and `.../0xff011000/slot.bin` are raw 43,008-byte payloads (10,901 file-backed bytes; 42,800 runtime footprint, including 16 KiB stack). The zero padding extends through the stack. They are **not** RKBOOT files. The check verifies exact ELF LOAD bytes, all vector branches, no undefined symbols, no DDR candidate symbols, and all ranges inside one slot. Fixed-address check, EL3, affinity, MMU and D-cache checks precede stack setup. The self-test configures only UART pinmux/UART and writes SRAM; it does not train DDR. Bus faults may halt silently, or a bus transaction can hang.

## Pack on the user's existing Linux repo (offline)

After extracting this archive, in its root:

```sh
python3 maskrom/pack_in_repo.py ~/disk/luban/RK3588_BareMetal
```

The script uses the existing repository `boot_merger`, writes only new files under `out/ddr-recovery-v36/0xff001000/`, changes the same three ini entries as `boot/sram.mk`, verifies the generated CODE471 table (2048-byte UsbHead, exact sram entry and framing CRC values), and runs the repo's own `--inspect`. No USB transfer. A real merger binary was not available in this environment, so this step has NOT been executed on an actual Rockchip container; the structural validator was exercised against synthetic fixtures only. If the repo has changed, the script refuses unexpected ini layouts. It intentionally never synthesizes a UsbHead. The full generated container also contains other original entries: do not send CODE472 or flash it.

After offline validation succeeds, optionally use the existing repository's CODE471-only tool on a freshly powered Maskrom board, serial 1500000 8N1:

```sh
cd ~/disk/luban/RK3588_BareMetal
sudo rkdeveloptool ld
sudo python3 tools/code471-usb.py out/ddr-recovery-v36/0xff001000/sram.bin --packed out/ddr-recovery-v36/0xff001000/rk3588-v36-selftest.bin
```

Do not use `rkdeveloptool db` for this test: it is a different loading path and may also execute CODE472. Never use flash/write/erase commands. No automatic retry. If the transfer fails or UART stays silent, capture terminal and UART logs and cold restart before further tests. A successful transfer is not proof of execution. Expected UART (not yet observed on hardware):

```
[V36] SRAM SLOT ENTRY
[V36] SRAM PARAM SELFTEST PASS; DDR NOT INITIALIZED
```

## Tests and limits

See `test_results_v36.txt`. 128 valid and 128 corrupted-pointer cases comparing the specialized and full preflight produced identical workspace bytes and access events. 12 malformed synthetic RKBOOT containers were rejected. ARM64 ELF and BIN were statically inspected, not executed. The V35 full core is not tested on silicon and does not fit one 64 KiB slot; subsequent DDR candidate needs optimized cold-only linkage or independently confirmed larger memory layout, omitted main stages, and live board verification. This is not a replacement DDR blob.
