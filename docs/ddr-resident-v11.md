# RK3588 DDR 常驻 Loader V11

> 历史 V11 记录。当前 v11.1 自研无返回启动和 MIPI C 应用见根目录 README；旧汇编 MIPI 诊断已删除。

## 已验证基线与新功能

V9 已实测连续两次热加载及 512 KiB 读回 SHA256 一致；V10.1 实测 8-bit SDR eMMC 初始化、USB 枚举和日志前缀。V11 新增独立应用槽、串口 Shell、复用 SRAM 应用的调用返回机制、MIPI C 绘图诊断的返回入口。V11 尚未完成交叉编译和实机验证。

## 首次更新（当前 V9/V10 Loader 已运行）

```sh
git pull --ff-only
make resident-hot
sudo python3 tools/hotload-ddr.py out/self-usbplug-emmc/code472.bin --run
```

冷启动则使用 `make resident-loader` 及原来的 `rkdeveloptool db` RAM-only 镜像。串口保持原波特率。等待出现 `cc@rk3588:~$ `。

## 独立应用

```sh
make apps
sudo python3 tools/ddr-app.py out/ddr-apps/hello.bin
sudo python3 tools/ddr-app.py out/ddr-apps/emmc.bin
sudo python3 tools/ddr-app.py out/ddr-apps/mipi.bin
```

串口执行 `run app`，确认返回提示符；再 `run emmc`，验证保护性 MBR 和 GPT 签名；最后 `run mipi`，观察原 C 绘图画面、关屏和返回。上传可选 `--run`，但运行期间不要并发发送其他 USB 命令。普通应用退出后不重新枚举 USB，不重新初始化 DDR。MIPI 保留原程序的冷态检查、专用帧缓冲和有序关闭；当前每个 Loader 生命周期最多尝试一次，且再次运行仍必须满足硬件冷态检查。屏幕不是常驻 GUI。

## Shell 命令

help、clear、cls、version、status、usb、emmc、apps、run app、run emmc、run mipi、mipi、echo <text>。Ctrl-L 清屏，Ctrl-C 取消输入，Backspace 删除。清屏采用 ANSI 终端转义序列。

## ABI 与边界

DAP1 (0x31504144)，ABI 1，入口偏移 16，类型 0=普通、1=MIPI、2=eMMC。各应用最大 64 KiB，无自动 BSS 初始化，应用栈独立 16 KiB；复用上传暂存区 0x05000000 和 CRC32，再用 d5 安装、d6 执行。API 提供 puts、ticks 和受限只读 eMMC 单扇区接口（缓冲须在应用栈内）。

- 0x06000000 普通应用；0x06200000 MIPI；0x06400000 eMMC。
- 0x06600000–0x06603fff 应用栈。
- 原 MIPI 帧缓冲 0x10000000 起及其 C 绘图栈不变。

应用与 Loader 同为 EL3，属于可信实验代码，无进程隔离、抢占或强制退出；应用运行期间暂停 USB 软件轮询，但不主动断开 USB。应用必须合作返回，不得破坏 Loader/USB 状态。MIPI 保留原冷态限制，错误看串口日志，不保证所有硬件故障下均能返回。Loader 热更新会清空应用槽元数据，需要重新上传。未实现 Flash 写入和擦除。
