# 历史构建脚本

保留此前 DDR、USB、eMMC、应用与 SRAM 独立验证构建。脚本从本目录自动返回仓库根目录，兼容 Makefile 原有命令。正式系统以根目录 CMake 为入口，默认无 BootROM 返回；历史镜像只允许 RAM-only 诊断。
