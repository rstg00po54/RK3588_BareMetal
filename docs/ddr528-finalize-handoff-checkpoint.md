# Fixed 528 MHz final MMIO and handoff serialization checkpoint

Offline only; no board, physical MMIO or storage writes.
Original v1.18 SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365.

Original complete-run memory audit after final map:
- b924 calls 20cc; ATAG chain at 001fe000.
- b92c calls ce24, after 22 of the final 40 MMIO writes.
- b94c calls 160c(x0=104000,x1=ff0125d0,w2=130,w3=8).
  Actual instructions 1624 stp w2,w3 to stack, 162c copy 16 bytes,
  1630..163c copy 304 table bytes to destination+16.
  Header bytes 8..15 are not explicitly initialized in 160c.
  Zero in the modeled reference is not an established format requirement.
- b964 calls debug helper; 110000 starts DBGC, observed 80 bytes.
  Debug serialization not recovered.

ATAG chain in observed model:
 offset / words / magic / checksum (when present)
 0   5  54410001  none
 20 12  54410050  f968b524
 68 48  54410052  ded32643
 260 36 54410059  8944060d
 404 16 54410058  4d707aa4
 468 76 5441005a  0cc2025a
 772 zero terminator (8 bytes)
Total 780 bytes. Original a98..ae4 checksum: initial 47c6a7e6,
for each byte h ^= (h<<5)+(h>>2)+byte, 32-bit unsigned wrap.
Hash covers header plus payload, excludes final hash word.
Original b8c adds headers, checksum, terminator and handles existing
tag chains; new code only serializes the observed fixed empty-start
chain. Not an arbitrary tag editor. Payload sizes 36,180,132,52,292.
No interpretation of undocumented fields. Source bytes exported from
ideal sparse DDR in the actual original complete-run interpreter.

post528_handoff.c native GCC -O2 -Wall -Wextra -Werror test:
320-byte parameter record and 780-byte ATAG chain match original
byte for byte. Mutation recomputes checksum, leaves other records
unchanged; insufficient capacity/null payload rejects before writes.
AArch64 Clang -Os freestanding compiled, object 1944 bytes.
Payload generation (including original bf80 geometry-dependent
record) and debug record remain open. Serializer takes explicit
reserved bytes; does not silently invent original stack contents.

post528_finalize.c wraps existing map528_publish and post528_late:
18 map writes -> 4 descriptor+24 writes -> ATAG callback
-> 18 CE24 writes -> parameter callback. Caller-supplied buffers and
callback only; no physical backend, no implied permission to write
DDR. Debug record generation and original detailed memory-write
granularity are not represented. Native test runs against actual
existing map528.c (blob 44f52f349960737c0a98f1c1fa3dc1df8acb886d),
map528.h (55a2143d669b96515435ac01993782e99d253852),
and post528_late.c (6e05e1659d38746d4dca9dfb43a2365a9cf02897).
Mock explicitly models hiword write masks for guarded CE24 readback.
All 40 ordered address/value writes match original [7600,7640);
callback positions 22 and 40 checked; failure of either stops and
incomplete late mask rejected. Callback test uses dummy buffers
independent of the serializer test. AArch64 Clang object build PASS.
No claim of full original register-state equality or DDR I/O.
All six added source/test/header Git blob hashes checked against
locally compiled versions.

Reproduce:
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_handoff.c boot/ddr_cold/test_post528_handoff.c -o /tmp/test-handoff
    /tmp/test-handoff
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_finalize.c boot/ddr_cold/map528.c boot/ddr_cold/second528_plan.c boot/ddr_cold/post528_late.c boot/ddr_cold/test_post528_finalize.c -o /tmp/test-finalize
    /tmp/test-finalize
    node tools/ddr-v118-second-trace.js reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin --main-528 --main-complete --handoff

Original export flag tested: returned 0, 7640 MMIO writes,
320/780/80 bytes, all five checksum values independently recomputed.
Next: continuous native pre-store orchestration including original
geometry and low-frequency PHY post, temporary-window memory tests,
generation of actual handoff payloads, full firmware build and SRAM
size/stack/readback guards. No new target test yet.
