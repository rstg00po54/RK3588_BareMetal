# RK3588 固件文件说明与启动流程

本文说明当前工程生成的五种主要固件文件，以及后续目录和产物重构拟采用的名称。五个文件实际上由两个独立链接的程序及三种打包产物组成。

> 注意：下文的新名称是拟采用的命名方案，尚未实施重命名。当前构建、上位机命令仍使用原文件名。协议内部的 CODE471、CODE472 标识保持不变。

## 1. 文件名称对照

| 当前文件名 | 拟采用名称 | 内容与用途 |
|---|---|---|
| `code471.bin` | `bootloader.bin` | 一级引导程序，原始二进制 |
| `code472.bin` | `os.bin` | DDR 常驻裸机系统，原始二进制 |
| `loader.bin` | `rk3588.bin` | MaskROM 单次下载救援镜像 |
| `loader-payload.bin` | `os.img` | eMMC 系统镜像，RLB1 格式 |
| `idbloader.img` | `bootloader.img` | eMMC 一级引导镜像，RKNS 格式 |

以下各节同时使用新旧名称，便于理解与查找现有代码。

## 2. bootloader.bin（code471.bin）

一级引导程序的原始二进制，运行在芯片内部 SRAM 中。

主要职责：

- 初始化 PLL、时钟和 DDR，完成 LPDDR4X 1848 MHz 训练。
- 正常 eMMC 启动时，通过 PIO 初始化 eMMC，读取系统镜像。
- 检查系统镜像的长度、入口及 CRC32，将其加载至 DDR 并跳转执行。
- 在 RAM 下载路径中完成相应的 USB 接管或单镜像交接。

当前已验证的 eMMC IDB 中，CODE471 对齐后的载荷为 128 KiB。具体大小随构建配置而变。

此文件本身不含 eMMC 所需的 RKNS 头，不能直接当作 idbloader.img 写入 LBA64。

## 3. os.bin（code472.bin）

裸机系统的原始二进制。当前主要功能包括 UART Shell、RockUSB、eMMC HS200/ADMA2、FAT32 只读文件系统、DAP1 应用加载和执行、固件自更新等。

DDR 常驻版本运行入口为 `0x03001000`。当前镜像约 70 KiB；布局所允许的上传及持久化载荷上限为 16,707,584 字节（约 15.93 MiB），并非已实测满容量，也不是整个系统可用的 DDR 容量。

IRAM 旧版本运行于 SRAM，原有 64 KiB 限制与 DDR 版本不同。日常开发主要编译及更新 DDR 版本的 code472.bin。

## 4. rk3588.bin（loader.bin）

将一级引导程序和带 RLB1 头的系统镜像打包成一个 MaskROM 下载文件。两个程序仍分别编译和链接，不是合并为一个程序。

```text
loader.bin
+------------------------------+
| CODE471 / bootloader.bin     |
| 固定布局及必要对齐填充        |
+------------------------------+
| RLB1 头                      |
+------------------------------+
| CODE472 / os.bin（对齐填充）  |
+------------------------------+
```

进入 MaskROM 后，使用自研上位机 rkboot 一次下载到 RAM；一级引导初始化 DDR，检查内嵌镜像，将系统复制至 DDR 并跳转。启动过程本身不烧写 eMMC。

单镜像受 SRAM 下载及工作区布局限制，不能直接将 DDR 常驻版本的 15.93 MiB 上限套用于 MaskROM 单次下载。正常开发已可通过 eMMC 系统自更新完成，MaskROM 主要用于首次安装、诊断及救援。

**不能将 loader.bin 直接写入 LBA64 或 LBA2048。**

详见 [MaskROM 单镜像启动](loader-single-image.md)。

## 5. os.img（loader-payload.bin）

为 code472.bin 添加自研 RLB1 镜像头，并将载荷补零到 512 字节扇区边界。用于 eMMC 自主启动，固定从用户区 LBA2048（1 MiB 偏移）开始存放。

```text
loader-payload.bin
+------------------------------+
| RLB1 镜像头（512 字节）      |
+------------------------------+
| CODE472 / os.bin             |
| 512 字节扇区对齐填充         |
+------------------------------+
```

RLB1 头部字段均采用小端序：

| 偏移 | 大小 | 内容 |
|---|---:|---|
| 0x00 | 4 字节 | RLB1 magic |
| 0x04 | 4 字节 | 格式版本 1 |
| 0x08 | 4 字节 | 对齐后的载荷长度 |
| 0x0C | 4 字节 | 载荷 CRC32 |
| 0x10 | 4 字节 | 入口指令校验值 0xD5034FDF |
| 0x14 | 4 字节 | 前 20 字节的 CRC32 |
| 0x18–0x1FF | 488 字节 | 零填充 |

打包工具：[`tools/pack-loader-payload.py`](../tools/pack-loader-payload.py)。

CRC32 用于检查数据完整性，不是安全签名。正常 USB 自更新使用原始 code472.bin，由更新协议生成并写入相应的 RLB1 格式。

## 6. bootloader.img（idbloader.img）

为 code471.bin 添加 BootROM 可识别的 RKNS 非安全启动头及扇区对齐填充。

```text
idbloader.img
+------------------------------+
| RKNS 镜像头（2048 字节）     |
+------------------------------+
| CODE471 / bootloader.bin     |
| 512 字节扇区对齐填充         |
+------------------------------+
```

固定存放于 eMMC 用户区 LBA64（32 KiB 偏移），由 BootROM 识别并加载到 SRAM。镜像头记录单阶段载荷偏移、扇区数及 SHA256 完整性校验信息。当前使用的是非安全启动格式，不涉及 OTP 或安全启动签名配置。

打包工具：[`tools/pack-idb.py`](../tools/pack-idb.py)。

此镜像通常在首次安装或一级引导程序升级时使用，不需要随每次系统更新重复烧写。

## 7. 正常上电启动流程

```text
芯片内部 BootROM
        |
        | 识别 eMMC LBA64 的 RKNS 镜像
        v
idbloader.img -> CODE471（SRAM）
        |
        | 初始化 PLL、DDR、eMMC
        | 读取 LBA2048 的 RLB1 镜像并校验
        v
loader-payload.bin -> CODE472（DDR 0x03001000）
        |
        | 初始化 eMMC 高速模式、USB、Shell
        v
cc@rk3588:~$
        |
        | FAT32 挂载、文件读取、应用加载
        v
DAP1 独立应用执行并返回 Shell
```

正常上电启动不需要主机上传固件，也不需要依赖原厂 DDR 初始化程序、USBPlug、U-Boot 或 Linux。

## 8. 日常开发使用哪个文件

| 文件 | 使用场景 | 使用频率 |
|---|---|---|
| code471.bin | 一级引导开发、双文件 RAM 启动 | 低 |
| code472.bin | 系统开发、USB 自更新 | 高 |
| loader.bin | MaskROM 单镜像下载与救援 | 低 |
| loader-payload.bin | 安装系统启动镜像、离线校验 | 安装或迁移时 |
| idbloader.img | 安装或升级一级引导 | 极低 |

日常修改 Shell、文件系统、应用管理等功能时，主要关注 code472.bin（拟改名 os.bin）。其他镜像按构建配置由构建系统生成。

当前仍使用旧文件名，例如 DDR 版本日常更新：

```sh
cmake --preset ddr
cmake --build --preset ddr -j
sudo build/preset-ddr/host/rkboot/rkboot update-loader \
    build/preset-ddr/bin/code472.bin \
    "$(mktemp -d)/old-slot.bin" --yes
```

若新镜像超出现有启动槽，先确认新增区域已预留，再显式允许扩展。当前自更新仍为单槽，更新失败不要直接重启。无需每次额外备份整个 32 MiB 启动区；上位机现阶段仍要求保存旧槽。MaskROM 保留为安装、故障救援及尚未开放的特殊写入操作手段。

相关资料：[eMMC 自主启动](emmc-direct-boot.md)、[固件自更新](loader-self-update.md)、[日常开发](daily-development.md)。

