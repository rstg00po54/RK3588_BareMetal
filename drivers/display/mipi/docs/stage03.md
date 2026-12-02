# Stage 03 - Samsung DCPHY TX

Reference: Linux drivers/phy/rockchip/phy-rockchip-samsung-dcphy.c, https://codebrowser.dev/linux/linux/drivers/phy/rockchip/phy-rockchip-samsung-dcphy.c.html ; DSI2 register cross-check: https://codebrowser.dev/linux/linux/drivers/gpu/drm/bridge/synopsys/dw-mipi-dsi2.c.html .

PLL formula Fout=2*Fin*(M+K/65536)/(P*2^S). VCO 2.6-6.6GHz; PFD 6-30MHz; M 64..1023; signed K -32767..32767; S 0..6; P limited by 6-bit register. Candidate solver uses bounded integer search in Hz, rather than copying kernel rounding/retry behavior. It returns failure if no legal candidate. Caller must check actual frequency and tolerance. No implicit target bump. For a 24MHz reference and 960Mbps lane rate: P=1 M=80 K=0 S=2. Reference frequency is an example, board must verify actual clock.

Pure register-plan generation uses mask/value, NOT Rockchip high-half write mask; PHY is ordinary MMIO read-modify-write. UINT32_MAX means full write. PLL plan deliberately excludes PLL enable, rejects >2.5Gbps pending SSC implementation. Disable PLL first, configure bias/timings, then enable and poll status offset 0x140 bit0 with 20ms timeout. Lane plan is separate and only valid after PLL lock. Clock lane 0x300; data lane bases 0x400..0x700. Reset release and >=100us calibration after enabling. No MMIO writes in this module. Bias values, rate-dependent timing table, PHY resets, power, and rollback not implemented. DSI2 status bits 16/17/18 and command register offsets from stage02 rechecked.

Host tests are source-level until actually run. No board validation. Do not treat this as flashable firmware.
