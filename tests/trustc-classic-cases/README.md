# C Kernel Cache Lab 安全用例

各目录包含 C 输入和生成的 `.tc`。L01、L02 和 T01 可在仓库根目录运行 `cmake --build build-trustc --target check-converter-security`。

| 用例 | 触发方式 |
| --- | --- |
| S01 栈越界 | 默认触发。正常对照用 `-DKCLAB_S01_SKIP_OVERFLOW` |
| S02 堆越界、S03 路径越界 | 传任意参数。S02 无参数时返回 65 |
| S04 目录项越界 | 传任意参数。编译 `module_probe.c` 时加入 `source/original/include` |
| T01、T03 释放后使用 | 默认触发。正常对照分别用 `-DKCLAB_T01_SKIP_DANGLING_READ` 和 `-DKCLAB_T03_SKIP_DANGLING_READ` |
| T02 重复释放 | 默认触发。正常对照用 `-DKCLAB_T02_SKIP_SECOND_FREE` |
| L01、L02 泄漏 | 传任意参数。L02 有堆版和栈版 |
