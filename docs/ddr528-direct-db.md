# Direct DDR528 diagnostic via rkdeveloptool db

The default monitor-upload build is unchanged. DIRECT=1 uses
out/ddr528-direct, fixed entry 0xff001000, the same guarded DDR
test body, automatic UART2 M0 startup and the monitor's 24 MHz
timer initialization sequence. It does not start the USB shell or
run an original DDR binary/USBPLUG.

The packing tool invokes the existing rkbin boot_merger with all
code paths replaced by the autonomous SRAM image, preserves the
generated 2048-byte UsbHead and exact SRAM CODE471 entry, deletes
CODE472 and loader entries/payloads, and recalculates RKBOOT CRC32.
The upstream rkdeveloptool DownloadBoot implementation loops over
the CODE471 count first and CODE472 count second; zero CODE472
count means no second transfer. Other rkdeveloptool versions
may differ. No storage commands are used.

Build known A/B baseline (not the unresolved vendor-reference
late training path):
~~~sh
make -f boot/ddr528-physical.mk DIRECT=1 direct-pack -j$(nproc) \
LIVE_CPPFLAGS='-DDDR528_COLD_SIGNATURE=\"/tmp/rk3588-ddr528-cold.h\" -DDDR528_ALLOW_TEMP_WALK -DDDR528_VENDOR_DSU_PRELUDE -DDDR528_PHASE_MEM_DIAG -DDDR528_SKIP_LATE_TRAINING -DDDR528_RANGE_TEST'
~~~

Power-cycle into MaskROM. Open the same UART terminal as before.
~~~sh
sudo rkdeveloptool db out/ddr528-direct/rk3588-ddr528-direct.bin
~~~
Expected new UART markers:
- DDR528 DIRECT CODE471 ENTRY
- DIRECT TIMER PASS
- cold signature PASS
- RANGE round PASS (three rounds)
- status 00000000528f0011

No timerinit, usbstart or second upload. Use fresh cold boot for
every execution. Transfer success alone is not a DDR test result.
If db fails after the last transfer, check UART; do not retry
without cold power cycle. If no output, use the previous monitor
path to diagnose entry. Do not use ul, wl, erase or other
persistent storage commands with this image.

Offline validation: exact assembly and linker blobs assembled and
linked for both bases with a stub C body using Clang/LLD; ELF entry,
vector alignment and slot size assertions passed. Extracted new
UART/timer routines compiled for AArch64. The new packer passed
the CRC reference vector, synthetic RKBOOT structural and payload
preservation checks, idempotence, and malformed input rejection.
The full integrated build, actual boot_merger-generated container
and hardware direct boot have not been verified here. The user
repository's full source checkout and merger executable were
not available in this container. This change deliberately leaves
the training algorithm, access policy, DSU restore and previous
verified monitor build intact.
