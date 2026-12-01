# DDR1848 main orchestration, default narrow path

Compose the existing V36-derived prefix, MR5 command, 50BC temporary
mapping, walking-bit tests, four per-channel late training stages and
final BB34 map adapter. Stop after B520; no DDR readiness or handoff.

Original default header word at +0x40 = 0x0d680000: bits 21/22 set,
bit23 clear. H+F8 and H+100 are zero. AB0C reads MR5 on CH0 rank 1;
keep the command even though its original use is UART output. AB44
branches around 26F0 for type8. ABE4 performs the walking-bit test.
A250..A268 derive VREF flags; A298..B1AC loop through late channels.
B1B8 branches directly to B4E0 and B51C calls BB34. Other paths
(including alternate VREF flags, recovery/retry and diagnostic printing)
are intentionally not reproduced. A23C's vendor global R pointer
publication is replaced by explicit relocated R arguments; the
original absolute scratch memory is not written. No claim of continuous
original instruction equivalence.

The main composition is callback-only. Explicit approval of the
temporary apertures is required before any DRAM accesses; this is a
caller contract, not hardware access validation. Any error terminates;
never retry a partial initialization. Final capacity is derived from
geometry, not a full capacity or stability test.

Actual local validation:
- 18 main contract cases: 1 success, 9 injected stage failures, 2
  config rejections, 1 real walking-bit corruption, 5 input rejections.
  Real bridge functions; mocked prefix, MR5, 50BC, late training and
  BB34. This is not an all-native integration run.
- Freestanding AArch64 object compiled for vendor1848_main.c.
- Re-ran V36 test_main_map.py: 32 cold-to-map model cases (217504
  synthetic events), 128 standalone map cases. 1088 + 4352 mapping
  MMIO events match original BB34; map rejections and MRR failure
  also passed.

Reproduce with V36 extracted (or imported) source directory S:
```sh
D=boot/ddr1848
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$D" -I"$S" \
 "$D/test_vendor1848_main.c" "$D/vendor1848_main.c" \
 "$D/vendor1848_bridge.c" -o /tmp/vendor1848-main-test
/tmp/vendor1848-main-test
clang -target aarch64-none-elf -ffreestanding -std=c11 -O2 \
 -Wall -Wextra -Werror -I"$D" -I"$S" -c "$D/vendor1848_main.c" \
 -o /tmp/vendor1848-main.o
```

Next: run real combined callback model through all modules, recover
post-B520 and final handoff, and verify access policy before a linked
SRAM board image. Fixed-528 physical firmware unchanged.
