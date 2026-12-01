# 1848 MHz DRAM VREF scan fragment

New vendor1848_scan.c composes the existing 9270 bounds, 93a4
voltage setter, V36 adjust_3af4 output-buffer mode and seven-point
selector. Scope: original adc0..afc8, type8, 1848 MHz, single rank.
Caller must already have entered the late paused state. It is
not a complete late-channel implementation or a physical backend.

Original scans from high to low in steps of 10 around current
voltage +/-100, clipped to bounds on the same 10-unit lattice.
Each iteration broadcasts MR14/MR15, clears a 12-byte record,
calls 3af4 with NULL phase0 and phase1 output pointer, and saves
the requested value (not the quantized return) if all relevant
measurement fields are nonzero. Restore starting voltage before
scoring. Our selector retains invalid rows in diagnostics and
compacts valid indices for identical selection. Reject <7 valid
rows rather than allowing original unsigned underflow. Timeout
is terminal without further MRW. No selected voltage application,
PHY VREF phase, MR shadow update, late resume or publication.

Actual local verification:
- Re-ran user V36 oracle/test_full.py using copies of the same
  unified adjust_full/apply/sample sources in the oracle directory:
  1728 cases, 78008 ordered MMIO/helper events, 433/433 distinct
  instructions, 503 rejected samples; bounded timeout passed.
- New native C scan test with actual V36 dfs_native_call and
  adjust_3af4: 48 scenarios (4 channels x 4 banks x 3 response modes),
  28592 callback reads, 22640 writes. Normal 21 candidates,
  zero-valid candidate rejection after restore, immediate timeout.
  Synthetic model has constant nonzero samples for the normal case,
  so the strict tie rule selects the first center (490).
- AArch64 freestanding compilation of new module passed.
- GitHub hashes of new source/test files matched tested local files.
- No complete original instruction trace comparison of this composed
  scan yet; no physical 1848 test, no changes to existing 528 firmware.

With V36 already staged by tools/import-v36-high.py, reproduce:
~~~sh
S=out/ddr1848-model/unified/src
D=boot/ddr1848
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$S" -I"$D" \
 "$D/test_vendor1848_scan.c" "$D/vendor1848_scan.c" \
 "$D/vendor1848_set.c" "$D/vendor1848_voltage.c" \
 "$D/vendor1848_vref.c" "$S"/*.c -o /tmp/vendor1848-scan-test
/tmp/vendor1848-scan-test
~~~
Next: recover preceding PHY VREF phase and final rank voltage
application / MR shadow logic, then join to original high late
training and compare against the continuous interpreter.
