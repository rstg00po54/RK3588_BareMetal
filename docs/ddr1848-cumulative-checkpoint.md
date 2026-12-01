# DDR1848 cumulative offline checkpoint (2026-12-01)

This checkpoint adds the cumulative group, late-entry, late-channel, bridge,
and temporary-map fragments to ddr528-live-probe. No change to fixed-528 or
the existing physical build. Base vendor blob: 8d5e55ebf63d94618b448b79757b1f07733fd076.
Requires the existing V36 import under out/ddr1848-model/unified/src.

Scope: cold LPDDR4X type 8, 1848 MHz, four identity-mapped single-rank channels,
bank zero. Callback-only; no physical backend or final map publication.
- A2E4 group scan, 15 candidates; CCB4 save and ACB4 per-rank op 0x10
  (not 0x14); late-channel adapter composes PHY/DRAM VREF, lane sweep, CD78 restore.
- Gate provenance: header+0xa selects configuration word group, read +0xc;
  frequency >1065 and config bits21/22. Default 0x0d680000 -> gate 3.
  Adapter accepts gate 0 or 3 only; mixed gates rejected.
- ABE4 walking-bit test: 128 writes/128 reads across four channels at ch<<33.
  Destructive to first 64 bytes of each temporary aperture; DO NOT execute
  until original temporary map and physical access policy verified.
- 1174 pure packing, 50BC narrow plan: preserves intermediate word pairs;
  actual MR8 values required. Temporary scheduler size 0x40 (4 GiB aperture)
  is not actual channel capacity. CB78/B98C and real 50BC MMIO remain open.
- Failure after MMIO starts is terminal; cold restart, no blind retry.

Historical local checks: group 5 mocked and 3 native cases; entry 24 cases;
late-channel 120 contract tests (stub training and actual CD78); bridge
20 gate and 7 walk cases; 1174 4096 instruction-differential fixtures,
164/164 decoded instructions, 44 invalid narrow-plan cases. AArch64
freestanding objects compiled. No continuous full-original trace comparison,
linked SRAM image, board test, or CI run claimed.

Reproduce after importing V36:
```sh
S=out/ddr1848-model/unified/src
D=boot/ddr1848
CFLAGS="-std=c11 -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections"
cc $CFLAGS -I"$S" "$D/test_vendor1848_group.c" "$D/vendor1848_group.c" -o /tmp/group
/tmp/group
cc $CFLAGS -I"$S" "$D/test_vendor1848_group_native.c" "$D/vendor1848_group.c" "$S/training_high_dispatch.c" "$S/high_train.c" "$S/training_math.c" -Wl,--gc-sections -o /tmp/group-native
/tmp/group-native
cc $CFLAGS -I"$S" "$D/test_vendor1848_late_entry.c" "$D/vendor1848_late_entry.c" "$D/vendor1848_group.c" "$S/dfs_post.c" "$S/training_high_dispatch.c" "$S/high_train.c" "$S/training_math.c" -Wl,--gc-sections -o /tmp/late-entry
/tmp/late-entry
cc $CFLAGS -I"$S" -I"$D" "$D/test_vendor1848_late_channel.c" "$D/vendor1848_late_channel.c" "$S/dfs_post.c" -Wl,--gc-sections -o /tmp/late-channel
/tmp/late-channel
cc $CFLAGS -I"$S" -I"$D" "$D/test_vendor1848_bridge.c" "$D/vendor1848_bridge.c" -o /tmp/bridge
/tmp/bridge
python "$D/test_vendor1848_tempmap.py"
```

Next: implement B98C and CB78, compose the original 50BC MMIO sequence,
then verify continuous original/native traces before permitting physical access.
