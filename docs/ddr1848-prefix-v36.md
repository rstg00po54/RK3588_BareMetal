# Vendor-default cold prefix (V36 integration, 2026-12-01)

Preserve the physically proven fixed-528 direct-db baseline.
New boot/ddr1848/vendor1848_prefix is callback-only. Exact source
archive SHA256 is checked by tools/import-v36-high.py; it copies only
source and oracle fixtures into out/ddr1848-model, no USB/flash and no
modification of the working physical build.

Original unmodified v1.18 interpreter snapshots at 9e24, a8b8, aa04:
H+e8..100 = 0,13,1,1,0,0,0. H+ec/f0/f4 had been zero in the
V36 relocated workspace. R+1b0 changes from 528 to 1848. Default
header words +48=5100, +88=210738, not fixed-528 patches. Set these
observed H fields for the narrow board configuration; general
derivation of all header flags is not claimed. First STAT&7 must
be zero, skip CED0, clear primary/mirror map words, run first
stage, validate single-rank LP4X geometry on all four channels,
run V36 native second stage including 41b8 high dispatch and 3af4.
Stop after aad0 (before 50bc and late training). No map publication.
Suppress original diagnostic-only geometry report. Patch V36
probe pulse under VENDOR1848_PREFIX only; preserve other builds.
No physical backend included.

Ran actual import script against supplied archive:
512 second-pass oracle cases (13824 ordered events, helpers hooked),
5 helper failures, 6 invalid configurations, 32 native second-pass
models (42128 events); 16 new 4-channel prefix models (103936
events), warm-state, MR8 timeout, dual-rank rejection. Both modified
modules compiled freestanding AArch64 with Clang. Exact tested
Git blobs verified for new files and patched probe.
Native full prefix not yet compared write-for-write to continuous
original instruction replay under identical MMIO replies.

Unmodified vendor main: offline high PHY completion scripted by
acknowledging PHY+684 bit0 when bits1/2 request; all second-pass
channels and 50bc, 128 walk reads/writes reached. Checkpoints:
9e24=2 writes, a8b8=1842, aa04(CH0)=2618, ab40=3518, ab44=3636.
Extended 2-million-instruction interpreter run still hits limit at
late VREF scoring loop afa8..afac; this is a model limitation, not
a proven hardware hang. Original late high path includes MR14 and
MR13 commands, additional 3af4 and other helpers, not merely the
528 sweep or third low-frequency MODE8. Do not reuse the low path
as a substitute. Need recover high VREF sample bounds, original
50bc/late/DFS handoff and exact access policy. Full SRAM linked
image and board high-frequency test not done; no board action now.
