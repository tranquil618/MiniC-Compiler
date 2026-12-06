# MiniC Compiler

编译原理期末项目。词法与语法生成器分别读取外部规则，分析器输出 Token 与 AST，语义和 IR 模块生成 LLVM IR。优化与机器码生成是课程选做项。

当前版本为 C++17 工程骨架，提供公共头文件、规则和联调样例。CLI 支持 `--help`，编译源码会返回失败。核心算法由团队成员实现。

## 构建

```sh
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

基础构建需要 CMake 3.16 和 C++17 编译器。CTest 检查各公共头文件能独立编译。

## 分工

| 成员 | 模块 |
| --- | --- |
| A | 词法分析器生成器、Token 和词法规则 |
| B | 语法分析器生成器、AST 和 DOT 导出 |
| C | 语义分析与 LLVM IR 生成 |
| D | CLI、构建、运行时、集成与选做后端 |

公共签名、规则、运行时 ABI 和测试预期见[接口规范](docs/interface-spec.md)。模块联调可从 [fixtures](tests/fixtures/README.md) 开始。
