# 工程整理说明

## 整理边界

归档基线 `f9e450658183d6479ab95b9c928b5c6d82bb3739`，分支 `archive/pre-cleanup-20261202` 完整保留整理前的代码和参考资料。

DDR1848 正式源文件按用途分目录，`vendor/` 存放原厂逻辑的 C 重建；`tests/` 存放测试，`tests/fixtures/` 存放原始反汇编及字节夹具。移除 `core/` 中与 `vendor/` 完全相同的 prefix C/H 副本。仅调整构建和测试路径，不改变寄存器访问、训练算法、启动逻辑。

U-Boot 与 Linux 参考树移出主分支，保留 `reference/rkbin`。如需查看或恢复参考树（不会改动提交历史）：

```sh
git fetch origin archive/pre-cleanup-20261202
git restore --source=origin/archive/pre-cleanup-20261202 --worktree -- reference/u-boot reference/linux-6.1
```

旧实验、文档与工具不删除；部分历史记录中的路径代表当时的目录结构，需按新目录查找。主分支减少的是当前检出的文件，不是 Git 历史体积。未经实际链接分析不删除其他 DDR 模块。

## 历史启动实验

`boot/legacy/` 集中保存 v02–v09 的源码、独立构建文件和对应文档。所有阶段的相对 include 关系和 `out/vXX` 产物路径保留。`tools/build-ddr-test.sh`、`tools/build-ddr528.sh` 及 `boot/ddr-bus-diag.mk` 已更新路径；旧的 `make -f boot/vXX.mk` 改用 `make -f boot/legacy/vXX.mk`。
