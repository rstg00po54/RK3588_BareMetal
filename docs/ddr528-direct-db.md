# 通过 rkdeveloptool db 直接运行 DDR528 诊断

默认 Monitor 上传构建不变。DIRECT=1 使用 out/ddr528-direct，固定入口 0xff001000，相同的受保护 DDR 测试主体、自动 UART2 M0 启动及 Monitor 的 24 MHz 定时器初始化序列。不启动 USB Shell，也不运行原厂 DDR 二进制/USBPLUG。

打包工具调用现有 rkbin boot_merger，将所有代码路径替换为自主 SRAM 镜像，保留生成的 2048 字节 UsbHead 和精确 SRAM CODE471 条目，删除 CODE472 与 Loader 条目及载荷，重新计算 RKBOOT CRC32。上游 rkdeveloptool DownloadBoot 先遍历 CODE471 数量，再遍历 CODE472 数量；CODE472 为零意味着无第二次传输。其他 rkdeveloptool 版本可能不同。不使用存储命令。

构建已知 A/B 基线（不是尚未解决的原厂参考后期训练路径）：
~~~sh
make -f boot/ddr528-physical.mk DIRECT=1 direct-pack -j$(nproc) \
LIVE_CPPFLAGS='-DDDR528_COLD_SIGNATURE=\"/tmp/rk3588-ddr528-cold.h\" -DDDR528_ALLOW_TEMP_WALK -DDDR528_VENDOR_DSU_PRELUDE -DDDR528_PHASE_MEM_DIAG -DDDR528_SKIP_LATE_TRAINING -DDDR528_RANGE_TEST'
~~~

断电进入 MaskROM，打开之前的 UART 终端。
~~~sh
sudo rkdeveloptool db out/ddr528-direct/rk3588-ddr528-direct.bin
~~~
预期新增 UART 标记：
- DDR528 DIRECT CODE471 ENTRY
- DIRECT TIMER PASS
- cold signature PASS
- RANGE round PASS（三轮）
- status 00000000528f0011

无需 timerinit、usbstart 或二次上传。每次执行均需全新冷启动。传输成功本身不是 DDR 测试结果。若最后一次传输后 db 失败，检查 UART；不得不经冷断电直接重试。如果无输出，使用此前 Monitor 路径诊断入口。禁止对此镜像使用 ul、wl、erase 或其他持久化存储命令。

离线验证：使用 Clang/LLD 与 C 主体替身，对两个基址的精确汇编和链接 Blob 进行汇编与链接；ELF 入口、向量对齐及槽大小断言通过。提取的新 UART/定时器例程通过 AArch64 编译。新打包器通过 CRC 参考向量、合成 RKBOOT 结构及载荷保持检查、幂等性与畸形输入拒绝。当时此处尚未验证完整集成构建、真实 boot_merger 容器及硬件直接启动；容器内没有用户仓库完整源码检出及 merger 可执行文件。本改动特意保留训练算法、访问策略、DSU 恢复和此前已验证 Monitor 构建。
