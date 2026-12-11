# C2TC

将 C 源码转译为 TrustC，基于cpp2rust设计实现。

## 核心组件

| 组件 | 用途 |
| --- | --- |
| [`converter2`](c2trustc/converter2/) | 用 Clang 解析 C 源码，分析指针和对象的访问方式，按规则改写 C 库调用，输出 TrustC 的 `.tc` 和 `.th` 文件。 |
| [`libc2tc`](libc2tc/) | 生成的代码用运行库的 `Ptr<T>` 表示受检指针，用 `AnyPtr` 表示受检的 `void *`。运行库管理对象生命周期，并在读写时检查访问边界。 |
| [`libc2tc-macros`](libc2tc-macros/) | 提供转译时的代码生成工具和编译时展开的 TrustC 宏，用于结构体的字段访问、默认初始化和字节表示。 |
| [`rules_trustc`](rules_trustc/) | 提供 C 类型和库函数的转译规则，主要用于适配refcount模型。 |

## Linux 构建

构建需要上游 TrustC 的 LLVM/Clang 15、C++20 标准库、CMake 3.20+ 和 Ninja。生成规则和运行测试需要 Python 3.8+。运行库、宏和规则的 Makefile 测试需要 GNU Make，运行库与宏测试还需要 `rg`。

以下使用 TrustC 提交 `c0a08cba5368`。同一套工具链用于构建 C2TC、`libc2tc` 和生成的 TrustC 程序。 [TrustC 源码](https://gitee.com/trustc/llvm-project/tree/c0a08cba536889662ecfa461b0e830b477ff494a)

### 已有 TrustC

先将 `TC` 和 `TC_BUILD` 指向 TrustC 的源码目录和构建目录。

```sh
TC="$PWD/../llvm-project"
TC_BUILD="$TC/build"
```

检查 `$TC_BUILD/lib/libclang-cpp.so.15` 是否存在。若缺少这个动态库，在已有的 TrustC 构建目录补建 `clang-cpp` 目标。

```sh
cmake --build "$TC_BUILD" --target clang-cpp
```

### 构建 C2TC

```sh
cmake -S . -B build-trustc -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER="$TC_BUILD/bin/clang" -DCMAKE_CXX_COMPILER="$TC_BUILD/bin/clang++" \
  -DLLVM_DIR="$TC_BUILD/lib/cmake/llvm" -DClang_DIR="$TC_BUILD/lib/cmake/clang" \
  -DTRUSTC_CLANG="$TC_BUILD/bin/clang" -DLIBTC="$TC/libtc"
cmake --build build-trustc --target c2trustc libc2tc
```

生成的程序链接本地静态库 `build-trustc/libc2tc/libc2tc.a`。如需指定 Python 解释器，可传入 `-DPython3_EXECUTABLE=/path/to/python3`。

### 首次构建 TrustC

如果还没有 TrustC 构建目录，设置上面的 `TC` 和 `TC_BUILD` 后运行以下命令，再构建 C2TC。

```sh
cmake -S "$TC/llvm" -B "$TC_BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DLLVM_ENABLE_PROJECTS=clang -DLLVM_TARGETS_TO_BUILD=X86 -DENABLE_TC=ON -DENABLE_CSTAR=OFF \
  -DCLANG_BUILD_MEMSAFE=OFF -DCLANG_BUILD_CONCURRENT_RV=OFF
cmake --build "$TC_BUILD" --target clang clang-cpp clang-resource-headers
```

## 转译

```sh
./build-trustc/c2trustc/c2trustc --file tests/scalar.c --o build-trustc/scalar.tc
./build-trustc/c2trustc/c2trustc --dir build-input --out-dir build-trustc/translated
```

`--file` 可配合 `--cflags=-Iinclude` 等编译参数使用；`--cflags` 可重复传入。`--dir` 从 `compile_commands.json` 读取配置，配合 `--out-dir` 分别生成 `.tc` 和 `.th`，保留相对路径。同一头文件在不同源文件中生成的内容有冲突时会报错。其他选项见 `--help`。

批量评测需要检查整个 C 源码树时，给出源码根目录：

```sh
./build-trustc/c2trustc/c2trustc --dir build-input --out-dir translated --all-files path/to/source
```

`--all-files` 盘点源码根目录下的 `.c` 和 `.h`。构建目录、输出目录和 `.git` 不参加扫描，编译数据库显式列出的 C 文件仍会处理。已有构建命令的 C 文件按原参数转译。未被包含的头文件借用一条 C 编译命令的选项，通过临时翻译单元生成独立的 `.th`。缺编译命令或不能转译的文件会逐个报告，已成功处理的文件仍会输出。存在失败时退出码为非零。

如果觉得生成的代码太长，可以`--pretty`

可用 `--file foo.h --o foo.th` 单独转译 C 头文件。头文件按 C 解析，条件编译和包含路径由 `--cflags` 指定。生成的 `.th` 可由 TrustC 源文件包含。

默认不生成 `#line`。用 `--file` 或 `--dir` 转译时加上 `--source-lines`，可为能追溯到原始 C 源码的受检访问标注行号。用 TrustC clang 加 `-g` 编译后，可以在 GDB 回溯里查看这些位置。

## 测试

```sh
cmake --build build-trustc --target check-converter-smoke
python3 tests/cjson/run_official.py --build-dir build-trustc
```

运行库、宏和规则的测试目标分别是 `check-library`、`check-macros` 和 `check-rules`。

`[C2TC-UNSUPPORTED]` 表示遇到了工具暂不支持的语法、类型或库调用。`[C2TC-INTERNAL]` 表示工具内部错误。

转译和构建阶段也会看到 Clang 诊断、命令行错误和环境错误。运行生成程序时，悬垂指针、越界等检查失败会由运行库以 `libc2tc:` 开头报告。

## 整体说明

### 1. 编译通过不等于程序安全

c2trustc 的转译模型来自 cpp2rust：它把 C 的所有权、借用、指针来源和生命周期映射到 TrustC 的受检运行时。很多在原生 C 里“编译能过、运行时 UB”的行为，在生成代码里会保留为运行时检查，比如空指针访问、悬垂指针、越界、重复释放、借用冲突、类型/布局不匹配。

因此转译成功只说明代码生成正确，不说明程序没有未定义行为。具体 UAF 等问题还是需要在运行时/测试中暴露。

#### T01 示例

以 `tests/trustc-classic-cases/T01_use_after_free/` 为例。C 代码中，`kclab_journal_commit_audit_ticket` 执行了 `free(retired)`，但 `ticket.completion_snapshot` 仍指向同一块内存；随后 `kclab_reclaim_audit_completion` 读取 `*ticket->completion_snapshot`。这是 use-after-free。

原生 C 编译不报错；生成的 `.tc` 也能编译。只有运行时受检访问才会发现：

```text
libc2tc: The pointer refers to an object whose lifetime has ended.
```

当前错误在读取 `completion_snapshot` 时就触发，而不是等到最终的 `*ticket->completion_snapshot`；它仍然正确捕获了这次 use-after-free。

用 TrustC clang 加 `-g` 编译后，可运行 `gdb -q -ex run -ex bt --args <t01 可执行文件>` 查看报错位置。转译时加 `--source-lines`，还能显示可追溯的原 C 行号。如果转译时打开`--source-lines`，则部分会在生成的 `.tc` 里标注原始 C 源码行号，方便定位。

### 2. 为什么 rc.th 看起来比 cpp2rust 的 rc.rs 复杂很多

主要原因是 Rust 标准库免费提供的类型擦除、借用投影、动态分派和 `Any` 式类型恢复，TrustC 没有完整对应物，`rc.th` 必须手写这些等价层，所以会很复杂，也不好读，在库内的 `_Unsafe` 标识也比 Rust 多，但不代表转译代码更不安全，也不影响运行时报错判断。

几个具体例子：

| Rust 能力 | `rc.th` 里的替代 |
| --- | --- |
| `Rc<dyn Trait>` / `Weak<dyn Trait>` | `RcSlot`、`ErasedRc`、`ErasedWeak` + ops 表 |
| `Any` / `TypeId` / `downcast` | type token + release 函数 |
| `Ref::map` / `RefMut::map` | `C2TCNativeBorrow`、`BorrowRef` / `BorrowMut`、`C2TCBorrowAnchor` |
| `dyn Trait` vtable / fat pointer | `C2TCSliceRootOps`、`OriginalAllocOps`、`C2TCValueViewOps` |
| Rust enum / `Rc<dyn>` 原生布局 | `PtrSlot`、tag、`ErasedPtrKind` |

### 3. 为什么生成出来的代码看起来也比 cpp2rust 更复杂

本工具和 cpp2rust 都做了包装，但 Rust 有闭包、迭代器和成熟的 trait 等漂亮的语法糖，cpp2rust 可以把很多访问逻辑写成小的闭包和适配器；TrustC 没有等价的闭包和一些成熟的包装，生成器只能把它们展开成宏和一些显式 context。主要是 field 的处理上确实有点丑，或许后续会重构设计看看行不行。

几个具体例子：

| 场景 | Rust / cpp2rust 常见写法 | 当前替代 |
| --- | --- | --- |
| 字段投影 | 闭包读取字段 + `Ref::map` | `__c2tc_fields_*` + `C2TC_DEFINE_FIELD_PLACE` |
| 借用字段/记录 | `Ref::map` / `RefMut::map` 或 `with` 闭包 | `C2TC_WITH_MUT` / `C2TC_WITH_READ` |
| 访问 guard | 闭包 + `with` | `C2TC_PTR_ACCESS_WITH_GUARD` |
| 默认/克隆 | `#[derive(Default, Clone)]` / `impl` | `C2TC_DEFINE_DEFAULT` / `C2TC_DEFINE_CLONE` |
| 字节表示 | `trait ByteRepr` / `impl` | `C2TC_DEFINE_BYTE_REPR` |

### 4. 当前局限

工具局限：不支持并发/原子、内联汇编和 `setjmp`/`longjmp`；`volatile` 、复杂 goto/switch、用户宏展开、VLA 跨作用域、部分属性/位域、函数/擦除指针算术、一些未实现的库函数调用也不在支持范围。

另外本工具基于 cpp2rust 改造，虽然 cpp2rust 已经中稿今年的 PLDI，但工具不足似乎还不少，官方也在持续填补功能缺口，故本工具可能也会继承一些 cpp2rust 的问题，但会持续跟进修复。

方法局限：因为目的是生成完全 safe 的代码，将问题推到运行时展现，一方面性能肯定有损失，另一方面因为这要求所有代码都在所谓的 refcount 模型下，所以库函数需要适配，没有实现的库函数无法直接走 `_Unsafe`，必须手写适配代码。
