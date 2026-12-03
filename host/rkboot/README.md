# rkboot 自研主机工具（初版）

当前为 Linux C11/libusb-1.0 版本，独立编译，不依赖 rkdeveloptool 的源码、程序或 Python。只连接唯一的自研 V9+ Loader，检查 USB 描述符及接口。新增 MaskROM 下载、CODE472 热更新；新增应用上传、MIPI 入口与 USB Shell；Windows 适配仍待开发。

```sh
sudo apt install libusb-1.0-0-dev pkg-config
cmake -S host/rkboot -B build/rkboot
cmake --build build/rkboot -j
(cd build/rkboot && ctest --output-on-failure)
sudo build/rkboot/rkboot ls
sudo build/rkboot/rkboot info
sudo build/rkboot/rkboot verify-zero 0 128
sudo build/rkboot/rkboot verify-zero 61472640 128
```

read LBA 扇区数 文件：不覆盖已有文件。write LBA 文件 --yes：原始镜像必须为512字节整数倍，逐请求读回比较。erase LBA 扇区数 --yes / erase-all --yes：按实际擦除组检查对齐，单请求最多32768扇区，不自动扩大或重试。仅在设备端显式启用相应范围时可写擦。失败后可能已有部分操作完成；先检查 UART。普通擦除不是安全销毁。初版已在 GNU 9.4/libusb 1.0.23 编译并实机验证：ls/info、整盘擦除后的首中尾抽样全零、64KiB 写入及自动读回、独立读取与 cmp 均通过。尚未实测自研 erase/erase-all；抽样不代表全盘读回。

原始 RockUSB 命令编码、大小端、CSW、容量边界及显式写擦参数单独实现；保留现有 Python 启动/热更新脚本作为回退路径。

## RAM 启动和热更新（新增，待编译与实测）

```sh
./build/rkboot/rkboot selftest
sudo build/rkboot/rkboot hotload build/flash/bin/code472.bin --run
sudo build/rkboot/rkboot info
# 仅在已进入 MaskROM 时：
sudo build/rkboot/rkboot boot build/flash/bin/code471.bin build/flash/bin/code472.bin
```

boot 复用已实测的控制传输顺序和 CRC16/CRC32，校验 DDRUSBN1 签名，等待 Loader 枚举。不写 Flash。hotload 复用 D0/D1/D2/D4/D3，校验完整上传状态、CRC 和目标地址，只有 --run 才执行。热更新 ACK 不代表新 Loader 已就绪，使用 info 和串口验证。失败不自动重试。新增标准 CRC 测试向量；尚未在主机编译或板卡运行。

## 实机记录与应用工具

df2ea91 实机编译、selftest、C hotload、单组 erase + verify-zero、C boot、eMMC 查询均通过。新增 app、mipi、shell 命令（待编译与实测）：

```sh
sudo build/rkboot/rkboot app build/flash/bin/hello.bin --run
sudo build/rkboot/rkboot shell apps
sudo build/rkboot/rkboot mipi build/flash/bin/mipi.bin --run
sudo build/rkboot/rkboot shell
```

MIPI 仍仅允许冷状态初始化一次；RUN ACK 不是应用执行完成，观察 UART。触摸驱动不在此提交中。
