# Direct-db 基线已确认；受控的原厂物理轨迹对齐

用户的直接 CODE471 板卡日志 2026-12-01 031033 及后续日志：
direct timer PASS、cold signature PASS、DSU prelude PASS、
map 和 CE24 PASS、4 KiB scratch PASS、三轮 RANGE 通过
（每轮 0x40c00 次写入、0x40c08 次读取），status 528f0011，
DSU restore rc 0/pending 0。
1036 KiB 采样内存在旁路基线下通过。
不宣称全容量、长期数据保持或 DSU 恢复后 DDR 访问通过。

新的 VENDOR_PHYSICAL=1 要求 DIRECT=1，构建至独立的
out/ddr528-vendor-direct。它移除与仅主机使用的 DDR528_VENDOR_TRACE
相同的 52 次已知额外写入，同时保留其他全部安全检查、原始后期扫描、
半周期 MODE8、MMIO 白名单及冷启动特征值。
不能与 skip/retain 实验组合。
物理准入检查验证初始新写入的数据字，在每个后期通道完成后记录
保留数据和新写入数据；如果累计了任何诊断错误，则拒绝最终映射。
现有 mode8 结果日志仅使用已采集数据。
如果最终化成功，将执行原有的 4KiB scratch 测试；
status 528f0000 表示这项采样测试通过，而非全容量或完整原厂等价性。
跳过交接。

使用桩化的首次初始化、几何结构和 MR 事务进行限定范围的原生 GCC 测试：
基线 1104+968 次写入、仅主机对齐 1068+952 次、
物理对齐 1068+952 次。主机与物理对齐写入轨迹逐字节一致
（2020 次写入；轨迹日志还包含一行摘要；
SHA256 97350953dcdbcccf5d1622dee77f481250117bea6fd6137d3891929ab8058948）。
两个修改后的训练模块均通过 AArch64 裸机编译。
本地未测试完整链接的新镜像及 7640 次写入的完整重放。
没有新增 MMIO 地址。不要推断移除额外写入必然解决第三阶段的故障。

构建：
~~~sh
make -f boot/ddr528-physical.mk DIRECT=1 VENDOR_PHYSICAL=1 direct-pack -j$(nproc) \
LIVE_CPPFLAGS='-DDDR528_COLD_SIGNATURE=\"/tmp/rk3588-ddr528-cold.h\" -DDDR528_ALLOW_TEMP_WALK -DDDR528_VENDOR_DSU_PRELUDE -DDDR528_PHASE_MEM_DIAG'
~~~
仅在全新 MaskROM 状态下执行：
~~~sh
sudo rkdeveloptool db out/ddr528-vendor-direct/rk3588-ddr528-direct.bin
~~~
保留旧的 DIRECT=1 基线镜像用于比较。
