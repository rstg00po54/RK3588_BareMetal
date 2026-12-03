# rkboot 自研主机工具（初版）

当前为 Linux C11/libusb-1.0 版本，独立编译，不依赖 rkdeveloptool 的源码、程序或 Python。只连接唯一的自研 V9+ Loader，检查 USB 描述符及接口。暂不负责 MaskROM 下载、CODE472 热更新、Shell 或 Windows 适配。

```sh
sudo apt install libusb-1.0-0-dev pkg-config
cmake -S host/rkboot -B build/rkboot
cmake --build build/rkboot -j
ctest --test-dir build/rkboot --output-on-failure
sudo build/rkboot/rkboot ls
sudo build/rkboot/rkboot info
sudo build/rkboot/rkboot verify-zero 0 128
sudo build/rkboot/rkboot verify-zero 61472640 128
```

read LBA 扇区数 文件：不覆盖已有文件。write LBA 文件 --yes：原始镜像必须为512字节整数倍，逐请求读回比较。erase LBA 扇区数 --yes / erase-all --yes：按实际擦除组检查对齐，单请求最多32768扇区，不自动扩大或重试。仅在设备端显式启用相应范围时可写擦。失败后可能已有部分操作完成；先检查 UART。普通擦除不是安全销毁。初版尚未编译、实机验证；整盘擦除后抽样 verify-zero 不代表全盘读回。

原始 RockUSB 命令编码、大小端、CSW、容量边界及显式写擦参数单独实现；保留现有 Python 启动/热更新脚本，后续移植。
