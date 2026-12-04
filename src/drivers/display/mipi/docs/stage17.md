# Stage 17 — RK3588 board adapter

Integrates the existing PLL reader, CRU clock setup, VOP PMU power-on, stage07 preflight, DPHY GRF and DSI/VOP MMIO callbacks through rk3588_board_start/stop. Binding MMIO callbacks is now pure; the actual register access paths require authorized=1. No writes before board claim and exact clock plan. Board adapter exposes stage, stage_error, PMU and snapshot diagnostics. It refuses asserted bus/VP2/GRF/PMU/channel resets rather than guessing a release sequence. VOP bus reset IDs 836–841, VP2/GRF/PMU/channel IDs 849/851/856/857 cross-checked in U-Boot next-dev include/dt-bindings/clock/rk3588-cru.h.

Still requires actual board ops: claim verifies exclusive hardware ownership, DDR/CPU mapping, stable clock parents, root rates, QoS, panel wiring, and absence of DMA; prepare_vop verifies MMU bypass, standby, other planes disabled, output format and polarity; panel_power/backlight implement real board regulators/GPIO timing; quiesce proves DMA stopped even on partial failure. No GPIO guesses. Power/clock rollback is intentionally not automatic. Failed cleanup retains state and prevents reuse; clocks/mappings must remain valid. This is not a complete hardware-tested driver.

No board run; full repo build not verified. The stage13/16 read-only CODE472 payload remains the first hardware test. The old DDR repository is unchanged.
