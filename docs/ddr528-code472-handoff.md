# RK3588 vendor 528 MHz CODE472 handoff checkpoint

The 2026-11-30 UART log confirms the patched v1.18 CODE471 stage selected
LPDDR4X 528 MHz, detected four channels of 1024 MB each, and printed
channel hash masks 0x20/0x40 and bank masks 0xa00/0x1400/0x2800/0.
These agree with the reconstructed system map. DQS/DQ `l0` strings are
preserved as raw vendor output; their meaning is not inferred here.

The log did not contain `[BUS] VENDOR REFERENCE` or a CODE472 entry marker.
The rkdeveloptool DownloadBoot implementation sends every CODE471 entry
with request 0x471 and then every CODE472 entry with request 0x472. Thus
the DDR output alone proves CODE471, not execution of our diagnostic.

The prior pack script incorrectly substituted the custom diagnostic for
`FlashBoot` (the SPL used in the storage loader). That field is not the
CODE472 entry and must remain `rk3588_spl_v1.13.bin`. New script preserves
it and verifies actual packed CODE471/CODE472 entries, including the
2 KiB padding and Rockchip RC4 transform, before allowing use.

The vendor diagnostic now has a dedicated CODE472 entry point that prints
`[ENTRY] CODE472 start EL=<n>` before checking EL3 and 4 KiB alignment.
Then it prints `[ENTRY] EL3 ready` before the read-only register probe.
This separates three cases:
- no entry marker: CODE472 did not start or UART is unavailable at handoff;
- entry marker plus EL mismatch/alignment message: the entry started but
  the BootROM handoff context differs from assumptions;
- EL3 ready plus BUS lines: the diagnostic reached the probe.

Only use `rkdeveloptool db` with the RAM-only diagnostic loader. Never use
`wl`, `ef`, or flash the generated file. Capture both UART and host
terminal output. No new hardware run has been performed for this revision.
