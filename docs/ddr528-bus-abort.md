# First physical scratch access: external abort
Board log 20261130-030043: first rc=0 mask=f, second rc=0 and
readback faults=0, post CA/mode8 mask=f. System map rc=0 step=7,
all primary/mirror/sideband checks passed. Attempt at 02000000
then ESR_EL3=96000010, ELR_EL3=ff016954, FAR_EL3=02000000.
EC=25, DFSC=10 (synchronous external abort, not translation-table
walk), WnR=0. The read fault does not prove the earlier posted
store reached DRAM. No scratch pass. Need real bus evidence.
## Comparison
Use two separate fresh boots. Vendor CODE471 v1.18 with custom
read-only CODE472 (reference.bin) versus independent cold
initialization then map (cold.bin). Same bus_snapshot() in both.
TRM part2 lists PCTRL B+20090, PSTAT B+20114, ADDRMAP1 B+30004;
capture controller, ECC/status, all map words, PHY, GRF, active
timing-bank words, known clock/power state and OS_REG metadata.
Reference runs vendor default frequency (not identical to 528);
do not blindly copy frequency-dependent values. No new writes to
firewalls or training settings. Diagnostic variant skips scratch
stores, reads one word at 02000000 via probe32. Existing v02 vector
handler can recover only a synchronous abort at its designated load,
not a bus hang. Warm reference still requires a RAM-only MaskROM
download; do not flash. Both diagnostics stop after output.
## Build verification
Local reconstructed source blob hashes checked against branch:
snapshot 58398085c3afe7538a795bd66e6541bfd5229716
ref fb17001739bdbfd8c34f00e9144eb673e66ce6c8
live c419e7d173663bddbe7dfde150557fdace981588
make 3c777d27032335762b4e6b41fe3db94c27e9ed0a
v02 entry 5dff989e503ced9eace7b2be0f422b93b215dd6a
Actual Clang/LLD make all passed with signature: cold.bin 36836,
reference.bin 10212 bytes, no ELF relocations. GNU and vendor pack
not executed locally. Neither image has been run on the board.
## Instructions
    make -f boot/ddr-bus-diag.mk -j4 LIVE_CPPFLAGS='-DDDR528_COLD_SIGNATURE=\"/tmp/rk3588-ddr528-cold.h\" -DDDR528_MR14_DIAG'
    make -f boot/ddr-bus-diag.mk pack
Fresh MaskROM -> sudo rkdeveloptool db out/ddr528-bus-diag/vendor-ref.bin
Record UART BUS reference. If USB host waits after UART completion,
stop the host command. Fresh cold power cycle -> normal pure CODE471
SRAM monitor, timerinit, usbstart, sudo sram-usb run
out/ddr528-bus-diag/cold.bin. Record second UART BUS snapshot.
This is a diagnostic checkpoint, not a fix or final training.
