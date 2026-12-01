# Fixed-528 vendor trace alignment (offline only)

The previous normalized comparison excluded 52 independent C writes:
- 4 channels * 4 MR12 command writes after first CA selection;
- 4 channels * 5 unconditional PHY latch writes after first MODE8;
- 4 channels * 4 MR12 command writes after second CA selection.

The vendor guard at 0x9fe4..0x9fec and 0xaa08..0xaa10 uses
unsigned (freq-533)<=532; fixed 528 MHz yields 0xfffffffb.
The optional pulse is not selected. The previous MODE8 live-input
audit runs the original instructions, not a physical PHY model.

DDR528_VENDOR_TRACE omits only those deliberate additions. The CA
known-failing-gap rejection, bounded polls, and other safety checks
remain. It is prohibited in a freestanding build by preprocessor
guards. Existing physical candidates and baseline tests keep their
current behavior. This is not yet a physical fix.

Native GCC scoped test executed both variants using actual probe528,
train528, train528_mode8 and ca_scan sources, with stub first init,
geometry and MR command transactions. Results:
- probe: 1104 -> 1068 writes; 53 -> 49 MRR; 20 -> 16 pulses
- second CA/MODE8: 968 -> 952 writes; 40 -> 36 MRR
- full scoped write streams: 2072 -> 2020, exactly 52 deletions,
  no other address/value differences, verified locally.
- Clang AArch64 freestanding compilation with default behavior passed
  for both changed modules; host-only flag rejected in freestanding.
The native scoped fixture does not assert complete vendor equivalence.

Reproduce scoped count test:
```sh
cd boot/ddr_cold
for flag in '' '-DDDR528_VENDOR_TRACE'; do
  cc -std=c11 -O2 -Wall -Wextra -Werror $flag \
    test_vendor_trace_alignment.c probe528.c train528.c train528_mode8.c ca_scan.c \
    -o /tmp/ddr528-align-test
  /tmp/ddr528-align-test
done
```

The existing complete raw-word mock comparison now has an option:
```sh
node tools/ddr-v118-main528-compare.js --vendor-trace
```
It compares raw address/value pairs without calling normalize() and
requires the original 7640 writes in each synthetic score model.
The full comparison was not executed this turn: full checkout is
unavailable in the local container (GitHub DNS blocked); connector
edits were checked against native-tested blobs. Do not report it as
passing until run. No request for additional board testing.
