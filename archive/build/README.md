# 历史构建脚本

正式构建改为固定 DDR 常驻 OS，旧脚本不再作为当前分支的构建入口。需要复现原厂 USBPlug、ROM-return、早期 SRAM/DDR 探针、旧 IRAM resident 或 DDR 参数实验时，请在独立 worktree 使用精简前完整源码与构建规则：

```sh
git worktree add --detach ../RK3588_BareMetal-legacy 8412c678967b520df3dfb9a424b30561543405a9
cd ../RK3588_BareMetal-legacy
```

历史脚本中的源码路径以该提交为准。不要在当前分支运行这些历史启动构建或将旧镜像写盘。
