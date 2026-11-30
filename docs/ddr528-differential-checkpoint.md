# Original-instruction differential checkpoint (2026-11-30)

Scope: fixed four-channel LPDDR4X board, 528 MHz, v1.18 original
SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365.
All work below is offline. No board or flash writes.

## Actual tests
The C sources were copied into the local native build environment
and checked using git hash-object against the GitHub blob SHAs.
GCC -std=c11 -O2 -Wall -Wextra -Werror built both trace harnesses.
The original bytes were fetched via the connector and executed
with the existing restricted AArch64 interpreter, in a separate
runtime. Ordered write address/value pairs were hashed using FNV-1a32
over two little-endian u32 values per pair. Equal hashes are evidence,
not a mathematical proof of identical sequences. The repository
Node comparison runners compare entries directly when run together.

Combined 0x41b8 mask 0x18 after correcting 0x16c0 bit24:
Each original vector: 1750 instructions, 177 MMIO reads, 238 writes.
Native C: 242 writes, of which four at indexes 84..87 (zero based)
are the intentional final MR12 readback. After excluding exactly
those four writes, original/native hashes both:
- default: c09dc16f
- latest board CH0: 4a8f218f
- CH1 samples normalized to CH0: 20a6caaf
- CH2 samples normalized to CH0: 54aca147
- CH3 samples normalized to CH0: 88272277
- synthetic nonzero coarse vector: 61c31793
All C returns zero. Not an electrical or timing-margin simulation.

Isolated profile calls, original and native hashes both:
- controller0: 53 writes, 7877f15c
- electrical0: 16 writes, 56784818
- phy0: 22 writes, e614da40
- controller1: 52 writes, ebecab50
- electrical1: 16 writes, 56784818
- phy1: 22 writes, 40f27650

## Newly executed 50bc
Actual disassembly of a8b8..aa04 and aa08..aabc:
- a8b8 calls second 89dc; conditional H+100==1 path includes
  self refresh transitions and extra ZQ (a968..a988).
- aa04 invokes 41b8 mask 0x18, rank selection derived from geometry;
  aa30 calls the corrected 16c0, aa68 calls 3af4,
  aa94 writes AFC, aaa4/aab0 pulses B4 bit17.
- ab40 calls 50bc on the branch starting at aad0; whether that
  branch is taken depends on descriptor flags and parameter table.
- map528_publish reproduces the bb34 global map, not 50bc.

Extended interpreter executes cf38 (real hardware descriptor address
construction), clones the isolated generated CH0 profile into four
channels, seeds active channels and scripts MRR/ACK results.
50bc returned after 3002 instructions, 84 MMIO reads, 118 writes.
This is a void function; x0 at return is not a success code.
With B+580=07110204 (measured trained DFI) the original 50bc path
writes FD59C018=ffff0004, consistent with prior GRF experiment.
Without this seed change it writes ffff0008.
Other example writes in the synthetic model:
  F7000604=0000004a (current independent snapshot 000000c9)
  F7000038=00160098 (current independent snapshot 001600cd)
  FE000010=4f120a10 (current independent snapshot ff361d33)
  FE0C0E04=80000000 (not in current snapshot)
  F7010180=00000200 then 00000210 (current snapshot zero)
  FD58A208/20c, FD588088/8c, DDRSCH and additional GRF registers.
Values depend on descriptor and prior hardware state. Some writes
have hiword mask or self-clearing semantics. Do not replay them as
a register table. No new target code or security changes in this step.

Next audit 50bc subcalls 1174/dec/c6ec/2748/cb78 and their actual
geometry inputs, then full 89dc ordering; compare against the vendor
528 MHz reference at matched FSP and actual hardware state.
Do not infer completeness from isolated path matches.

## Reproduce without a board
    node tools/ddr-v118-combined-compare.js
    node tools/ddr-v118-profiles-compare.js
    node tools/ddr-v118-second-trace.js reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin --post50bc --trained-dfi

The newly committed exact Node runners have not yet been invoked
end-to-end in one local environment with the entire blob and checkout.
Native C and original-instruction results above were actually run.
Full firmware link and silicon verification still pending.
