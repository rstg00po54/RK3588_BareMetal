# 历史启动实验（v02–v09）

这些是早期 CODE472、USB、DDR 诊断的独立阶段实验。当前 DDR1848 正式源码仍在 `boot/ddr1848/`。本目录不参与正式构建；保留相互引用、源码和产物路径，供回归或后续移植参考。

从仓库根目录执行：

```sh
make legacy-build LEGACY_VERSION=v06
make legacy-pack LEGACY_VERSION=v06
# 或直接使用历史 Makefile
make -f boot/legacy/v06.mk pack
```

`docs/` 保存原阶段记录，历史产物仍在 `out/vXX/`。仅用于 RAM-only 诊断，禁止将诊断镜像写入 Flash。旧目录 `boot/vXX/` 和 `boot/vXX.mk` 已迁移，不提供占用原目录的兼容副本。
