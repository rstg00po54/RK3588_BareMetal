# DDR 与 MIPI 仓库整合

> 历史整合记录：旧汇编及第45阶段独立诊断目标现已删除。当前正式构建和实机确认见 [MIPI 原生 C 驱动](../../技术说明/MIPI原生C驱动.md)。下文保留原始整合背景，旧命令需在对应历史提交执行。

## 来源与范围

- DDR 基线：`911251a512a889f1a191fb86cb00582a6e36f929`。
- MIPI 来源：`rstg00po54/RK3588_MIPI_BareMetal` 的 `84a8f6596c59dbe2e087ee52a3c35c1ec07f82aa`，原始 Git 树 `64e56df22937eb43d0dca9f312b353d04e62420d`。
- 原样导入 101 个文件到 `drivers/display/mipi/`，原仓库保留历史。本提交不迁移 MIPI 的历史提交对象。
- 根目录新增独立构建入口，不改变 DDR 初始化、USBPlug、原有 `all`、`pack`、`clean` 目标行为。

## 编译与验证

```sh
make mipi-test
make mipi-build
make mipi-c-draw
```

交叉编译默认使用 `aarch64-linux-gnu-` GCC 工具链。源仓库的独立 CI 配置原样保留在模块下，根目录另设 MIPI 验证工作流。

## 联合启动待办

1. 核对目标板与 MIPI 面板（原工程 LubanCat 4IO / EBF410125）适配情况。
2. 先回归自研 DDR1848 和原厂 USBPlug 的已验证链路；再单独回归 MIPI 诊断。
3. 检查自研 DDR CODE471 返回 BootROM 后，CODE472 的入口、SRAM、时钟、电源、Cache、显存及栈约束。原第45阶段显存 0x10000000，假设栈区 0x10800000 至 0x10803fff，尚不是通用内存分配方案。
4. 另建 RAM-only 联合打包目标，替换原厂 DDR，实机验证后才能标记联合启动通过。

本次仅合并源代码，不新增联合启动镜像、不执行设备命令、不写 Flash。第45阶段目标 GCC 编译及实机状态需重新确认。
