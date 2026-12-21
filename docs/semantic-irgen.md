# 语义分析与 LLVM IR 生成

## 模块接口

C 模块以 B 的 `Program` AST 为输入，通过 `SemanticAnalyzer::analyze` 做静态检查。调用方在语义成功后调用 `IRGenerator::generate`，得到文本 `.ll`。两个模块只读访问 AST，错误追加到调用方传入的 `Diagnostics`。运行时声明采用 [接口规范第 8 节](interface-spec.md#8-语义与运行时契约)约定的 C ABI。

## 语义分析

第 6、7 章课件介绍按语法结构执行语义规则，本项目在 AST 建好后按源码顺序遍历语句，递归检查表达式。符号表采用第 8 章的栈式组织与最近嵌套原则。程序、块和单语句受控体各有相应的作用域。声明检查当前层，变量引用从内向外找。

声明先检查本层重名，再检查初始化式，最后登记名字。因此 `int a = a;` 在没有已有绑定时是错误，而 `int a = 7; { int a = a; }` 中的初始化式读取外层 `a`。赋值左侧和 `read` 的目标必须已声明。语义分析还检查表达式中的变量使用和整数字面量的 `0..2147483647` 范围。

## LLVM IR 生成

| 源码结构 | 生成方式 |
|---|---|
| 声明、引用、赋值 | 每条声明有独立槽位。入口块放 `alloca`，声明执行处放初始化 `store`，读取用 `load`。无初始化式时存入零。 |
| 算术、比较 | 先生成左右操作数，再生成父表达式指令。加减乘使用 `i32` 回绕运算，关系比较用 `icmp` 并将结果扩成 `i32` 的 0 或 1。 |
| 条件、循环 | 条件检查整数是否非零。分支结束后跳到汇合块，循环体结束后跳回条件块。嵌套语句的后续跳转从它实际结束的块发出。 |
| 除法 | 在 `sdiv` 前检测除零和 `INT32_MIN / -1`。错误块调用 `minic_division_error` 后以 `unreachable` 结束。 |
| `read`、`write` | 将 `minic_read` 的返回值写入目标槽位，将 `write` 参数求值后交给 `minic_write`。 |

`generate` 完成 AST 遍历后才打开输出文件，检查打开、写入和关闭是否成功。LLVM 工具用于验收生成的文件，C++ 模块编译只依赖现有 CMake 和 C++17 工具链。

## 测试与复现

在仓库根目录执行以下命令。CTest 通过后，`sum_even.ll` 等文件位于 `build/tests/irgen/`。

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Debug --parallel
ctest --test-dir build -C Debug --output-on-failure
```

模块测试用手工 AST 验证作用域、诊断和 IR 结构。集成测试由实际词法和语法分析器生成 AST，并验证语义正反例。以下命令用 Windows 上的 Clang 读取 IR，并链接测试目录内的运行时替身。

```powershell
$clangExe = 'C:\Program Files\LLVM\bin\clang.exe'
$artifacts = '.\build\tests\irgen'
& $clangExe -x ir -c "$artifacts\sum_even.ll" -Wno-override-module -o "$artifacts\sum_even.obj"
& $clangExe "$artifacts\sum_even.obj" .\tests\irgen\TestRuntime.c -I .\runtime -o "$artifacts\sum_even_test.exe"
'10' | & "$artifacts\sum_even_test.exe"
"ExitCode=$LASTEXITCODE"
```

已在 Windows x64、MSVC 19.44、Clang 23.1.7 上观察到以下结果。

| 用例 | 实测结果 |
|---|---|
| 全量 Debug 构建和 CTest | 构建成功，公共头文件、Lexer、Parser、语义、IR 和 C 模块集成共 6 项测试全部通过。 |
| `sum_even.mc` 输入 `10` | Clang 生成目标文件，链接测试运行时后输出 `30`，退出码 `0`。 |
| `runtime_calls.ll` 输入 `0` | 输出测试运行时的除法错误，退出码 `2`。 |
| `division_overflow.ll` | 执行最小整数除以负一时输出测试运行时的除法错误，退出码 `2`。 |

退出码 `2` 属于测试替身，项目 ABI 要求错误退出码非零。正式运行时和最终 CLI 的联调由团队集成阶段验收。

## 答辩准备

- 用内层 `int a = a;` 解释为什么先查初始化式，再登记声明。
- 用循环内声明解释为什么槽位在 `entry`，而初始化留在循环体。
- 用 `control_flow.ll` 画出一段嵌套分支，指出哪个基本块跳回循环条件。

## GenAI 使用记录

本模块开发使用 Codex 辅助解读课件、组织实现和测试、修改 C 模块代码及整理文档。构建、CTest 和命令行运行结果由成员在本机执行后记录。
