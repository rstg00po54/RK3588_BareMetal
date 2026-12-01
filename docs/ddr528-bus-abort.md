# 首次实机暂存区访问：外部异常

板卡日志 20261130-030043：first rc=0 mask=f，second rc=0 且回读故障=0，post CA/mode8 mask=f。系统映射 rc=0 step=7，所有主/镜像/旁带检查通过。尝试 02000000，随后 ESR_EL3=96000010, ELR_EL3=ff016954, FAR_EL3=02000000。
EC=25，DFSC=10（同步外部异常，并非页表遍历），WnR=0。读取故障不能证明此前已发出的写入到达 DRAM。无 scratch pass，需要真实总线证据。

## 对照

使用两次独立冷启动。原厂 CODE471 v1.18 配自定义只读 CODE472（reference.bin），对比独立冷初始化后映射（cold.bin）。两者使用同一 bus_snapshot()。
TRM part2 列出 PCTRL B+20090、PSTAT B+20114、ADDRMAP1 B+30004；采集控制器、ECC/状态、全部映射字、PHY、GRF、活动时序 Bank 字、已知时钟/电源状态及 OS_REG 元数据。
参考使用原厂默认频率（不等同 528），不要盲目复制频率相关值。不新增防火墙或训练设置写入。诊断版本跳过 scratch 写入，经 probe32 在 02000000 读取一字。现有 v02 向量处理仅能恢复指定加载的同步异常，不能处理总线挂起。热参考仍需仅 RAM 的 MaskROM 下载，不要写 Flash。两种诊断均在输出后停止。

## 构建验证

本地重建源码 Blob 哈希与分支核对：
snapshot 58398085c3afe7538a795bd66e6541bfd5229716
ref fb17001739bdbfd8c34f00e9144eb673e66ce6c8
live c419e7d173663bddbe7dfde150557fdace981588
make 3c777d27032335762b4e6b41fe3db94c27e9ed0a
v02 entry 5dff989e503ced9eace7b2be0f422b93b215dd6a
实际 Clang/LLD make all 配签名通过：cold.bin 36836，reference.bin 10212 字节，无 ELF 重定位。GNU 和原厂打包未在本地执行；两个镜像均未在板卡运行。

## 操作说明

    make -f boot/ddr-bus-diag.mk -j4 LIVE_CPPFLAGS='-DDDR528_COLD_SIGNATURE=\"/tmp/rk3588-ddr528-cold.h\" -DDDR528_MR14_DIAG'
    make -f boot/ddr-bus-diag.mk pack
冷启动进入 MaskROM -> sudo rkdeveloptool db out/ddr528-bus-diag/vendor-ref.bin
记录 UART BUS reference。如果 UART 完成后 USB 主机仍等待，停止主机命令。
再次冷断电 -> 正常纯 CODE471 SRAM Monitor，timerinit，usbstart，sudo sram-usb run out/ddr528-bus-diag/cold.bin。记录第二份 UART BUS 快照。
这是诊断检查点，而非修复或最终训练。
