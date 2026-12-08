# Windows 开发与 USB 连接

推荐使用 MSYS2 UCRT64 的 Bash 终端，保留原有 Linux 风格操作，同时生成 Windows 原生 x64 rkboot.exe。USB 直接经过 Windows WinUSB/libusb，不经过虚拟机或 USB/IP。

## WSL 中交叉编译 Windows 版（已有 MinGW-w64 和 libusb）

Windows libusb 1.0.30 的可选热插拔后端存在设备列表缓存问题（[上游 #1920](https://github.com/libusb/libusb/issues/1920)），统一使用同版本非热插拔构建，实际扫描间隔 200ms；Linux 热插拔不变。已有热插拔库保留在原安装目录，新的轮询库独立安装。

在仓库根目录执行：

```sh
bash tools/build-libusb-win.sh
cmake --preset rkboot-win
cmake --build --preset rkboot-win -j
cmake --install build/rkboot-win
/mnt/c/rkboot/rkboot.exe selftest
```

该预设只构建上位机，不构建 ARM64 固件；使用 x86_64-w64-mingw32-gcc 和 Windows x64 版 libusb 静态库，默认库目录为 `$HOME/.local/rkboot-win64-1.0.30-poll`。如库安装在其他目录，可在配置时追加 `-DRKBOOT_LIBUSB_ROOT=/实际路径`。安装位置默认 `/mnt/c/rkboot`，编译本身不会覆盖现有安装，只有执行 install 才复制 exe。交叉编译得到的 Windows 测试程序不直接作为 Linux 原生测试运行。等待命令启动时应显示 `200ms 轮询`；如果仍显示热插拔缓存警告，检查 CMake 的 RKBOOT_LIBUSB_ROOT 并重新链接。

## 安装及编译

从 https://www.msys2.org/ 安装 MSYS2，打开 UCRT64 终端。执行 pacman -Syu 更新；如要求退出，重新打开 UCRT64 后再次更新。

```sh
pacman -S --needed git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-libusb
git clone https://github.com/rstg00po54/RK3588_BareMetal.git
cd RK3588_BareMetal
cmake -S src/host/rkboot -B build/windows -G Ninja
cmake --build build/windows
ctest --test-dir build/windows --output-on-failure
./build/windows/rkboot.exe selftest
```

已有 Windows 本地仓库则直接 git pull --ff-only。Windows 版内部 rkboot shell 暂用逐行输入，保留命令执行和管道功能，不影响 MSYS2 Bash 本身的历史、补全和编辑功能。Linux 原有 Readline 不变。

## 连接 RK3588

关闭 VMware 和原厂烧写工具，正常上电后连接板卡。当前 rockusb.sys 不是 libusb 的 WinUSB 后端。使用 https://zadig.akeo.ie/ 的 Zadig，Options → List All Devices，核对 USB ID 为 2207:350b 后，仅给该设备安装 WinUSB。不要修改 USB Hub 或其他外设。安装可能影响原厂 Windows 烧写工具；可通过设备管理器重新选择原厂驱动或原厂安装程序恢复。三个阶段使用独立 VID/PID：MASKROM `2207:350b`、LOADER `1209:000e`、OS `1209:000f`。在 Zadig 中对每个实际出现的 ID 单独绑定 WinUSB。后两组是 [pid.codes 私人测试 PID](https://pid.codes/1209/000E/)，不具有全局唯一性，不能用于对外分发或量产；正式发布前需要申请专用 PID。旧固件的 `1209:0447` 或 OS 的 `2207:350b` 不再作为新自研设备接受；请同步重建 Loader、OS 和 rkboot，并通过 MaskROM RAM 启动验证。OS 协议不变，但依赖原厂 VID/PID 的工具不再直接识别新 OS。

先执行无写入验证：

```sh
./build/windows/rkboot.exe ls
./build/windows/rkboot.exe info
./build/windows/rkboot.exe shell version
```

确认正常后才测试应用上传、读写及更新。初次验证不要使用 write、erase、update-loader。MaskROM 仅用于 RAM 下载和救援；控制传输及重新枚举仍需实机验证。

## ARM64 固件编译

UCRT64 的普通 GCC 只生成 Windows x64 程序，RK3588 固件需要独立的 AArch64 ELF GNU 交叉工具链及 Python。当前正式固件构建仍使用已验证的 Linux aarch64-linux-gnu-gcc；推荐先在 WSL2 中仅做编译，MSYS2 直接运行 rkboot.exe，不启用 usbipd。Windows 原生交叉编译尚未验证。

如需在 PowerShell 使用 rkboot.exe，当前会话的 PATH 加入 MSYS2 安装目录下的 ucrt64/bin，或随 exe 提供对应运行时 DLL。
