# TrustC 规则

`src.c` 声明待匹配的 C 类型和函数，`bindings_*.tc` 指定 TrustC 类型和实现。规则生成在 `build-trustc/rules_trustc/`，可用 `--rules` 指定目录。

从仓库根目录运行 `cmake --build build-trustc --target check-rules`，单组可用 `check-rules-cstring` 等目标。
