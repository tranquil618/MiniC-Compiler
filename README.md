# MiniC Compiler

编译原理期末项目：自主实现 **Mini-C 词法分析器生成器**、**LR(1) 语法分析器生成器**、**语义分析器**、**LLVM IR（LLVM 17+ `ptr` 语法）代码生成器**，以及基于 LLVM 工具链与 C 运行时的**代码优化与原生机器码生成后端**。

## 核心特性

- **词法分析器生成器（`minic_lexer`）**：读取外部词法规则（`grammar/lexer.rules`），自主实现正则表达式解析、Thompson NFA 构造、子集构造法（NFA → DFA）与等价状态划分法（DFA 最小化）；支持最长匹配、规则优先级、行/列/字节偏移精确定位、`tokens.txt` 导出及 `nfa.dot` / `dfa.dot` / `min_dfa.dot` 自动机导出。
- **语法分析器生成器（`minic_parser`）**：读取外部上下文无关文法（`grammar/parser.rules`），自主实现增广文法、FIRST 集、LR(1) 规范项集族与 ACTION/GOTO 分析表构造、移进-归约引擎及悬空 `else` 冲突消解；构建 Mini-C 抽象语法树（AST），支持 `ast.dot` 与 `lr_items.txt` / `lr_table.txt` 导出。
- **语义分析与 LLVM IR 生成（`minic_semantic`、`minic_irgen`）**：支持块级与单语句控制流作用域、变量遮蔽、重声明/未声明检查、32 位有符号整数常量范围检查；生成跨平台 LLVM 17+ IR（Opaque Pointer `ptr`），自动将局部 `alloca` 提升至 `entry` 基本块，并在每次除法前插入除零与 `INT32_MIN / -1` 运行时保护。
- **优化、后端与运行时（`minic_backend`、`minic_runtime`、`minic` CLI）**：支持 `-O0`～`-O3` 优化、汇编 `.s` 与目标文件 `.o`/`.obj` 生成、链接 C 运行时（`minic_read` / `minic_write` / `minic_division_error`）输出可执行文件，并集成 Graphviz 一键渲染 AST 与自动机 SVG 图。

## 环境要求

- **基础构建与前端/IR 必做流程**：CMake 3.16+、C++17 / C11 编译器
- **选做后端（优化与机器码生成）**：LLVM 17+ / Clang（macOS 可使用 Xcode Clang 或 Homebrew LLVM，Windows 可安装官方 LLVM）
- **可视化渲染（`--svg`，可选）**：Graphviz（`dot`）

## 构建与测试

```sh
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

CTest 包含 10 组自动化测试，覆盖头文件契约、词法、语法、语义、IR 生成、C 流水线、运行时、前端集成、后端 IR 与端到端编译执行：

| 测试项 | 覆盖内容 |
| --- | --- |
| `minic_header_contract` | 全部公共头文件独立编译与接口签名校验 |
| `minic_lexer_tests` | 自动机构造与最小化、DOT 压缩标签、词法匹配、自定义外部规则与报错 |
| `minic_parser_tests` | LR(1) 分析表、运算符优先级与左结合、悬空 `else`、冲突检测与 AST 导出 |
| `minic_semantic_tests` | 作用域遮蔽、重声明/未声明、初始化自引用、常量范围检查 |
| `minic_irgen_tests` | LLVM IR 生成、控制流、除法保护与槽位提升 |
| `minic_c_pipeline_tests` | 词法 → 语法 → 语义 → IR 串联测试 |
| `minic_runtime` | `minic_read` / `minic_write` / `minic_division_error` 边界与异常退出 |
| `minic_frontend` | CLI 前端集成、`--dump` / `--svg` 及失败时残留产物清理 |
| `minic_backend_ir` | 独立 `.ll` 输入在 `-O0`～`-O3` 下的优化、汇编、目标文件与链接执行 |
| `minic_end_to_end` | `sum_even.mc`、`abs_diff.mc`、除零/溢出运行时报错与语义错误全流程 |

## 使用方式

```sh
# 1. 仅运行前端、语义分析与 LLVM IR 生成（输出 tokens.txt / ast.dot / output.ll）
./build/minic examples/sum_even.mc -o output

# 2. 完整编译至原生可执行文件（启用 -O2 优化），并导出自动机与 LR(1) 分析表
./build/minic examples/sum_even.mc -O2 --dump -o output
printf "10\n" | ./output/program   # 输出: 30

# 3. 同时使用 Graphviz 渲染 AST 与自动机 SVG 图（需安装 dot）
./build/minic examples/sum_even.mc -O2 --dump --svg -o output

# 4. 指定自定义外部词法/语法规则文件
./build/minic source.mc --lexer-rules path/to/lexer.rules --parser-rules path/to/parser.rules -o output

# 5. 直接对已有 LLVM IR 文件进行优化与机器码生成
./build/minic tests/fixtures/add14.ll -O2 -o output

# 6. 一键运行答辩演示脚本（展示全流程、多样例及四类报错）
./scripts/demo.sh
```

## 输出产物说明

| 阶段 | 输出文件 | 说明 |
| --- | --- | --- |
| 词法分析 | `tokens.txt` | Token 内部表达（`type`, 转义后 `lexeme`, `line`, `column`, `offset`） |
| 语法分析 | `ast.dot`（`--svg` 生成 `ast.svg`） | 抽象语法树 Graphviz 图 |
| 生成器展示（`--dump`） | `nfa.dot`, `dfa.dot`, `min_dfa.dot`, `lr_items.txt`, `lr_table.txt` | NFA/DFA/最小化 DFA 自动机与 LR(1) 规范项集族及分析表 |
| 中间代码生成 | `output.ll` | 未优化的标准 LLVM 17+ IR |
| 后端优化与代码生成（`-O0`～`-O3`） | `optimized.ll`, `output.s`, `output.o`/`output.obj`, `program`/`program.exe` | 优化后 IR、目标汇编、目标文件及链接运行时后的可执行程序 |

## 目录结构与团队分工

```text
MiniC/
├── include/minic/      # 公共数据契约与模块接口头文件
├── grammar/            # 外部规则文件（lexer.rules、parser.rules）
├── src/
│   ├── lexer/          # A：词法分析器生成器与 DFA 扫描器
│   ├── parser/         # B：LR(1) 语法分析器生成器与 AST 导出
│   ├── semantic/       # C：语义分析器
│   ├── irgen/          # C：LLVM IR 代码生成器
│   ├── backend/        # D：LLVM 优化、代码生成与链接后端
│   └── main.cpp        # D：CLI 驱动与全流程集成
├── runtime/            # D：C 运行时（read / write / division_error）
├── examples/           # 端到端演示样例（sum_even.mc、abs_diff.mc）
├── scripts/            # 答辩一键演示脚本（demo.sh）
├── tests/              # 契约测试、模块单元测试与端到端集成测试
└── docs/               # 接口与架构规范（interface-spec.md）
```

| 成员 | 负责模块 |
| --- | --- |
| A | 词法分析器生成器、`Token`、`lexer.rules`、`tokens.txt` 导出与词法测试 |
| B | LR(1) 语法分析器生成器、`AST`、`parser.rules`、`ast.dot` 导出与语法测试 |
| C | 语义分析器、LLVM IR 代码生成器与语义/IR 测试 |
| D | CLI 驱动、CMake 构建、C 运行时、LLVM 后端、Graphviz 集成与端到端测试 |

详细接口定义、文法规则与语义契约请参阅 [docs/interface-spec.md](docs/interface-spec.md)。
