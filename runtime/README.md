# MiniC 运行时

`runtime.h` 定义 C ABI。语义、退出行为及 LLVM IR 声明见[接口规范第 8 节](../docs/interface-spec.md#8-语义与运行时契约)。后端负责实现并链接运行时。
