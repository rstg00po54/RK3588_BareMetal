# 源码格式规范

自研 C 与头文件采用四空格缩进、K&R 大括号风格（左大括号置于上一行末尾），每行建议不超过 100 列；展开单行函数和循环体，保留 include 顺序、注释内容与现有控制流。不自动插入大括号或调整逻辑。

在仓库根目录执行（需要 clang-format 18）：

```sh
git ls-files -z -- '*.c' '*.h' ':(exclude)reference/**' | xargs -0 -r clang-format-18 --style=file -i
git diff --check
```

GitHub Actions 的「自研 C 与头文件格式整理」可在主分支手动运行。该工作流仅提交自研 C/H 格式变更，不强制推送，不修改 reference、原厂二进制、反汇编、汇编、链接脚本或构建脚本。格式校验不等同于目标编译及实机验证。
