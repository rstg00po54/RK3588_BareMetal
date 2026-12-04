# Stage 11: AArch64 primitives and MMIO adapter

aarch64_runtime provides 32-bit volatile MMIO with DSB SY, CNTFRQ_EL0 and CNTPCT_EL0 physical timer delay, and cache clean to PoC using CTR_EL0.DminLine and DC CVAC. Requires accessible registers, working timer and EL permissions, appropriate memory attributes and address mapping. A stalled timer or bus transaction cannot be fixed by software polling; not an exception handler. No startup assembly, linker script or boot payload yet.

display_mmio connects DSI host and Samsung DCPHY callbacks to RK3588 addresses, CRU reset descriptors and caller-provided read/write/delay. Offset bounds are not a guarantee that every register is safe. Explicit authorization must follow real power, clock, reset, mapping, GRF and ownership checks; caller must clear it after quiescing. Native backend assumes correctly mapped physical addresses; no blind scan. No shared clock writes. DCPHY 24MHz reference, supported exact lane rates 800/960/1000Mbps only. Board must match host link parameters to adapter and provide panel, VOP clock, power-domain and quiesce implementation.

The AArch64 runtime source was compiled locally using clang --target=aarch64-none-elf -std=c11 -Wall -Wextra -Werror -ffreestanding -fno-builtin -O2. Local GitHub DNS unavailable; full repository build and tests not verified. No board test.
