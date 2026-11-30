# DDR528 first successful CPU read and next scratch test

Board 20261130-070335, commit 9f23966: same-run cold map checks pass;
six baseline reads ABORT. The isolated EL3 secure-master diagnostic
then returns FFFFFFFF at 02000000, rc=1 and verifies restoration.
This is evidence for an access-policy contribution, not data integrity.
CE24 was not enabled. No other permission changes are needed for this
limited test; do not broaden access or use on a live system.

Next opt-in DDR528_DSU_PATTERN_DIAG (requires DDR528_DSU_SECURE_DIAG,
reviewed cold signature, BUS/MAP flags) reuses the same isolated
secure-master helper and restoration. With fresh physical cold boot,
no OS and disposable RAM, destructively test only 02000000..02000fff
from SRAM, first two complementary words then three whole-block passes
(address-derived, inverted address, alternating bits).
Every store uses DSB SY. A read or store synchronous abort at its
explicit probe instruction returns failure to the helper; the original
permission is then restored and verified. An asynchronous abort, fault
elsewhere, or bus hang is not recoverable here: cold power cycle.
No other RAM writes, no storage writes, no change to NS policy or
region controls. The test does NOT establish all 4 GiB, timing margins,
complete DDR training, or permission configuration for production.

Native test actually passed 3074 writes/3074 reads, simulated store
abort, load abort, adjacent alias, constant FFFFFFFF. AArch64 pattern
object and modified entry object assembled locally; disassembly checked
both exact probe sites and the exception return path. Full firmware
link and target run not yet verified.
Use existing SRAM monitor procedure (timerinit then usbstart).
Never retry without full power cycle. Keep default diagnostics intact.
