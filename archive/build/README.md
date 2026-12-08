# 历史构建与 USB 实验恢复索引

当前分支只维护统一 Loader + OS 的 CMake 构建，不再保留废弃的 USB 探测源码和旧构建脚本。其完整内容在清理前提交 `cf87ce714cfa317b88a2865566146a5b6a69d10f` 中仍可查阅：

```sh
git worktree add --detach ../RK3588_BareMetal-archive cf87ce714cfa317b88a2865566146a5b6a69d10f
```

该提交的归档脚本自身可能仍引用更早的布局，复现实验时按原归档说明使用精简前的历史基线：

```sh
git worktree add --detach ../RK3588_BareMetal-legacy 8412c678967b520df3dfb9a424b30561543405a9
```

旧 ROM-return、早期 SRAM/DDR 探针、原厂 USBPlug 及 IRAM resident 都不属于现行固件构建。不要把历史诊断镜像写入当前固化槽。DDR 指令对照和原厂参考文件仍保留在 archive/reverse/ 和 reference/rkbin/。
