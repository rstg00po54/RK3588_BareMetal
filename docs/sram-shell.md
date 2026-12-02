# 独立 SRAM Shell v0.1 与 UART 热更新

> 历史记录：该独立 SRAM Monitor / Shell 及其配套构建与主机工具已从当前主分支删除。需要复现实验时使用旧基线 `0a1f212`；当前系统采用 DDR 常驻 Loader / DAP1 应用。

早期独立 CODE471 探测在目标板 FF001000、EL3 通过，scratch PASS。该早期实验已移除。本 Shell 不初始化 DDR。

使用板卡 UART2 M0、1500000 8N1。入口代码采用已验证 UART 设置、私有栈、BSS 清零、EL3 异常向量表、有界接收和 CRC32。

Linux SDK 的 rk3588s.dtsi 声明系统 SRAM 为 FF001000 + EF000。选择两个不重叠的 64 KiB 槽：A FF001000..FF010FFF，B FF011000..FF020FFF。第二槽尚未在冷启动验证。Loader 不写这些槽之外的地址。不返回 ROM、不写存储、不初始化 DDR。
仅使用 boot/sram.mk 构建的可信二进制；CRC 不是身份认证。镜像必须位置无关，包括栈/BSS 和异常向量。接收器拒绝 MMU 或数据 Cache 已启用的状态。跳转前使 I-cache 失效。UART 超时依赖 24MHz 架构计数器持续运行。尚未完成全 SRAM 容量及复位模式测试。

首次加载：
```sh
make -f boot/sram.mk pack
sudo timeout -k 2s 15s rkdeveloptool db out/sram-shell/rk3588-sram-shell.bin
```
只需物理进入 MaskROM 一次。Shell 运行时 USB 超时属于预期。
UART 命令：help, info, test, load, run。
出现 READY 后关闭串口终端并运行（端口替换为实际设备）：
```sh
make -f boot/sram.mk all
python3 tools/sram-upload.py /dev/ttyUSB0 out/sram-shell/sram.bin
```
第二次更新应从 B 切换到 A。重新打开终端查看 info。上传失败时活动 Shell 保持不变，除非目标总线挂起；可通过复位/MaskROM 恢复。完全断电会丢失 SRAM 内容。
不要仅写 boot-mode 标记就尝试复位至 MaskROM：SDK U-Boot bootrom.c 表明 ROM 本身不会检查该寄存器，必须由早期 Bootloader 配合。UART 路径可用后再实现 USB 热下载。

提交时未编译或在目标板运行。原来可用的 Loader 未修改。
