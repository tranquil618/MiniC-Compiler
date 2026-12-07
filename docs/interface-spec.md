# MiniC 编译器架构与公共接口规范 V1.1

## 1. 概述与设计目标

本文档定义 MiniC 编译器项目的整体架构、公共头文件契约、词法/语法规则格式、语义与运行时 ABI 以及团队并行开发约定，供 4 位成员在并行开发阶段共同遵循。

课程依据：《编译原理-期末项目(2026)》第 1 页及附录第 4–6 页。项目要求自主实现词法分析器生成器与语法分析器生成器（输入外部规则文件，生成对应分析器），并完成 AST 可视化、语义分析、LLVM IR 中间代码生成以及选做的优化与机器码生成。所有核心编译算法必须由团队成员理解并自主实现。

## 2. 统一技术方案

- 语言与构建：C++17、STL、CMake（最低 3.16，启用 C 与 CXX 以支持 C 运行时），本地 CLI，无 Web 服务、数据库和 GUI 依赖。
- 核心算法：词法采用 Thompson 构造、子集构造法与等价状态法（DFA 最小化）；语法采用 LR(1) 分析法。
- 中间代码与后端边界：标准 LLVM IR 文本 `.ll`，版本统一锁定 **LLVM 17+**，指针语法统一锁定 **Opaque Pointer（`ptr`）**（不使用已废弃的 `i32*`），且 `.ll` 中不硬编码 `target triple` 与 `target datalayout` 以保证跨平台通用。IR 生成模块推荐直接生成标准 LLVM IR 文本（避免全组配置 LLVM C++ 开发库），后端优先调用 `opt`、`llc`、`clang`（在仅安装 `clang` 的环境亦可采用 `clang -x ir` 流程）。
- AST 可视化：导出 DOT 文件，由 Graphviz 渲染为 SVG；Graphviz 不作为基础构建的硬依赖。
- 代码约定：命名空间统一为 `minic`；公共头文件使用 `#include <minic/Token.h>` 风格；树节点与分析器对象采用 `std::unique_ptr` 管理所有权。
- 模块隔离：各模块拥有独立的子目录 `CMakeLists.txt` 与独立 CMake target，禁止直接 include 其他模块的 `.cpp`；编译产物统一进入 `build/`、`output/`，不提交本地生成文件。

## 3. 目录结构

```text
MiniC/
├── CMakeLists.txt
├── README.md
├── .gitignore
├── include/minic/
│   ├── SourceLocation.h
│   ├── Token.h
│   ├── AST.h
│   ├── Diagnostic.h
│   ├── LexerGenerator.h
│   ├── Lexer.h
│   ├── ParserGenerator.h
│   ├── Parser.h
│   ├── SemanticAnalyzer.h
│   ├── IRGenerator.h
│   └── Backend.h
├── src/
│   ├── lexer/                 # A（含独立 CMakeLists.txt）
│   ├── parser/                # B（含独立 CMakeLists.txt）
│   ├── semantic/              # C（含独立 CMakeLists.txt）
│   ├── irgen/                 # C（含独立 CMakeLists.txt）
│   ├── backend/               # D（含独立 CMakeLists.txt）
│   └── main.cpp               # D
├── grammar/
│   ├── lexer.rules
│   └── parser.rules
├── runtime/
│   ├── runtime.h
│   └── README.md
├── examples/
│   └── sum_even.mc
├── tests/
│   ├── contract/              # 公共头文件编译与契约检查
│   ├── fixtures/              # mock Token、AST、IR 的说明与样例
│   ├── lexer/                 # A（含独立 CMakeLists.txt）
│   ├── parser/                # B（含独立 CMakeLists.txt）
│   ├── semantic/              # C（含独立 CMakeLists.txt）
│   ├── irgen/                 # C（含独立 CMakeLists.txt）
│   └── backend/               # D（含独立 CMakeLists.txt）
└── docs/
    └── interface-spec.md
```

## 4. 公共数据契约

各公共头文件均使用 `#pragma once`，自行包含所需的标准库头文件，并将声明置于 `namespace minic` 内，不依赖偶然的传递 include。

### 4.1 SourceLocation.h

```cpp
struct SourceLocation {
    std::size_t line = 1;
    std::size_t column = 1;
    std::size_t offset = 0;
};
```

行列从 1 开始，offset 从 0 开始，按源文本字节计数；LF 换行，CRLF 视为一次换行（offset 前进 2 字节，line 加 1，column 重置为 1），制表符占一个列位置。V1.0 词法仅支持附录 ASCII 字符范围。诊断可复用此结构。

### 4.2 Token.h

```cpp
struct Token {
    std::string type;
    std::string lexeme;
    SourceLocation location;
};
```

类型使用字符串以支持外部规则扩展，类型名必须与语法规则的终结符一致；`EOF` 为保留名称。

| 类型 | 源码词素 |
|---|---|
| KW_INT, KW_IF, KW_ELSE, KW_WHILE, KW_READ, KW_WRITE | int, if, else, while, read, write |
| IDENT | [a-zA-Z_][a-zA-Z0-9_]* |
| NUMBER | [0-9]+ |
| PLUS, MINUS, STAR, SLASH | +, -, *, / |
| EQ, NE, LT, GT, LE, GE | ==, !=, <, >, <=, >= |
| ASSIGN, SEMICOLON, COMMA | =, ;, , |
| LPAREN, RPAREN, LBRACE, RBRACE | (, ), {, } |
| EOF | 空字符串 |

共 25 类实际词法符号，另加 `EOF`。匹配规则：最长匹配；等长按规则文件先后顺序；跳过空白；成功序列末尾恰好一个 `EOF`；空源文件也返回仅含 `EOF` 的序列。`NUMBER` 保留原文，由语义分析检查数值范围。`COMMA` 可识别但当前语法不接受。词法失败返回空序列并追加 Error。

### 4.3 AST.h

```cpp
enum class ASTNodeType {
    Program, Block, VarDecl, Assign, If, While,
    Read, Write, BinaryExpr, Identifier, Number
};

struct ASTNode {
    ASTNodeType type = ASTNodeType::Program;
    std::string value;
    SourceLocation location;
    std::vector<std::unique_ptr<ASTNode>> children;
};

using ASTPtr = std::unique_ptr<ASTNode>;
```

| type | value | children（固定顺序） |
|---|---|---|
| Program | 空 | 顶层语句序列 |
| Block | 空 | 块内语句序列 |
| VarDecl | int | Identifier, 可选初始化表达式 |
| Assign | 空 | Identifier, 表达式 |
| If | 空 | 条件, then语句, 可选else语句 |
| While | 空 | 条件, 循环体 |
| Read | 空 | Identifier |
| Write | 空 | 表达式 |
| BinaryExpr | 运算符原文 | 左表达式, 右表达式 |
| Identifier | 变量名 | 无 |
| Number | 数字原文 | 无 |

可选子节点缺失直接省略，不填 `nullptr`；其他子节点也不得为空。`Program`/`Block` 可为空。表达式节点只能为 `BinaryExpr`、`Identifier`、`Number`；括号、`StatementList`、`Factor` 等不单独成为 AST 节点。`Program` 位置取首个 token（空程序取 `EOF`），`Block`/语句取起始 token，`BinaryExpr` 取运算符位置，叶节点取对应 token。AST 由 B 构建并转移所有权，C 以 `const ASTNode&` 只读访问，不修改树。

### 4.4 Diagnostic.h

```cpp
enum class CompileStage {
    LexerGenerator, Lexer, ParserGenerator, Parser,
    Semantic, IRGeneration, Backend
};

enum class Severity { Warning, Error };

struct Diagnostic {
    CompileStage stage;
    Severity severity;
    std::string message;
    std::optional<SourceLocation> location;
};

using Diagnostics = std::vector<Diagnostic>;
```

模块向 `Diagnostics` 追加信息，不清空调用者已有内容；不直接向 `std::cout` 输出，不以异常作为正常编译失败的控制流。失败须产生 Error；主程序负责格式化输出并停止后续阶段。无源码位置时使用 `std::nullopt`。文件/规则错误的 `message` 应包含对应路径和行号（如已知）。

## 5. 对外接口签名与封装约定

- `Lexer` 与 `Parser` 为抽象接口类（含虚析构函数与纯虚方法），具体实现类（如 `DfaLexer`、`LR1Parser`）放在对应 `src/` 目录内部，无需改动公共头文件。
- `LexerGenerator`、`ParserGenerator`、`SemanticAnalyzer`、`IRGenerator`、`Backend` 的 `public:` 签名冻结；负责人如需内部状态，可仅在其对应头文件的 `private:` 区域增加私有成员或使用 PIMPL，不得修改已有 `public:` 签名。

### A：词法分析

```cpp
// Lexer.h
class Lexer {
public:
    virtual ~Lexer() = default;

    virtual std::vector<Token> tokenize(const std::string& source,
                                        Diagnostics& diagnostics) const = 0;

    virtual std::vector<std::string> tokenTypes() const = 0;
};

bool exportTokens(const std::vector<Token>& tokens,
                  const std::filesystem::path& outputFile,
                  Diagnostics& diagnostics);

// LexerGenerator.h
struct LexerGeneratorOptions {
    std::filesystem::path dumpDir;
};

class LexerGenerator {
public:
    std::unique_ptr<Lexer> generate(const std::filesystem::path& rulesFile,
                                    Diagnostics& diagnostics);
    std::unique_ptr<Lexer> generate(const std::filesystem::path& rulesFile,
                                    const LexerGeneratorOptions& options,
                                    Diagnostics& diagnostics);
};
```

`tokenTypes()` 返回规则中定义的全部非 `%skip` 词法类型名（不含 `EOF`），供集成阶段核对文法终结符。`options.dumpDir` 非空时，可顺带导出 `nfa.dot`、`dfa.dot`、`min_dfa.dot` 等展示产物。`exportTokens()` 由 A 实现，将 Token 序列按统一格式写入 `tokens.txt`。

### B：语法分析

```cpp
// Parser.h
class Parser {
public:
    virtual ~Parser() = default;

    virtual ASTPtr parse(const std::vector<Token>& tokens,
                         Diagnostics& diagnostics) const = 0;

    virtual std::vector<std::string> terminals() const = 0;
};

bool exportAST(const ASTNode& root,
               const std::filesystem::path& outputFile,
               Diagnostics& diagnostics);

// ParserGenerator.h
struct ParserGeneratorOptions {
    std::filesystem::path dumpDir;
};

class ParserGenerator {
public:
    std::unique_ptr<Parser> generate(const std::filesystem::path& rulesFile,
                                     Diagnostics& diagnostics);
    std::unique_ptr<Parser> generate(const std::filesystem::path& rulesFile,
                                     const ParserGeneratorOptions& options,
                                     Diagnostics& diagnostics);
};
```

生成失败返回 `nullptr`；`parse` 失败返回 `nullptr`，成功返回 `Program` 根节点。`terminals()` 返回文法中出现的全部终结符名称（不含 `EPSILON` 与 `EOF`），供集成阶段与 `Lexer::tokenTypes()` 核对。`options.dumpDir` 非空时，可顺带导出 `lr_items.txt`、`lr_table.txt` 等展示产物。`exportAST()` 为独立自由函数，不依赖 `Parser` 实例，便于单元测试和 mock 联调。

通用 LR(1) 表生成与移进-归约引擎应与 Mini-C 专用 AST 归约动作分离。B 在实现时应保留独立的通用 CST 或归约轨迹入口，并用另一套小文法验证生成器与移进-归约引擎的可复用性；`Parser::parse` 仅负责构造 Mini-C AST，遇到非 Mini-C 产生式时应安全报错而非崩溃。

### C：语义分析及 IR 生成

```cpp
// SemanticAnalyzer.h
class SemanticAnalyzer {
public:
    bool analyze(const ASTNode& root, Diagnostics& diagnostics);
};

// IRGenerator.h
class IRGenerator {
public:
    bool generate(const ASTNode& root,
                  const std::filesystem::path& outputFile,
                  Diagnostics& diagnostics);
};
```

先语义检查，后 IR 生成；成功返回 `true`，失败返回 `false` 并追加 Error。输出包含 `define i32 @main()` 的合法 LLVM 17+ IR（使用 `ptr` 语法，不硬编码 `target triple` / `target datalayout`），与约定 runtime ABI 一致，无需向 D 暴露 LLVM C++ 对象。循环体内的局部 `VarDecl` 对应的 `alloca` 应统一提升至 `@main` 的 `entry` 基本块，避免循环迭代导致栈溢出。

最小 LLVM IR 语法约定（LLVM 17+ 通用）：

```llvm
%x = alloca i32, align 4
store i32 %val, ptr %x, align 4
%v = load i32, ptr %x, align 4
```

其余指令使用标准 `i32` 算术（`add`/`sub`/`mul`/`sdiv`）、比较与扩展（`icmp`/`zext i1 ... to i32`）、控制流（`br`/`ret i32 0`）及运行时调用。

### D：优化与机器码生成

```cpp
// Backend.h
enum class OptimizationLevel { O0, O1, O2, O3 };

class Backend {
public:
    bool optimize(const std::filesystem::path& inputIR,
                  const std::filesystem::path& outputIR,
                  OptimizationLevel level, Diagnostics& diagnostics);
    bool generateAssembly(const std::filesystem::path& inputIR,
                          const std::filesystem::path& outputASM,
                          Diagnostics& diagnostics);
    bool generateObject(const std::filesystem::path& inputIR,
                        const std::filesystem::path& outputObject,
                        Diagnostics& diagnostics);
    bool link(const std::filesystem::path& objectFile,
              const std::filesystem::path& executableFile,
              Diagnostics& diagnostics);
};
```

`Backend` 负责工具链与 runtime 路径配置（可由 D 增加构造参数或配置对象，不修改上述方法签名），不依赖进程当前目录隐式寻找 runtime。输入输出文件不得同路径覆盖；子进程失败或工具缺失应产生 Error。默认 `O2`；`O0` 保留未优化 IR。

标准 LLVM 17+ 工具链命令约定：
- 优化：`opt -S -passes="default<O2>" input.ll -o optimized.ll`（`O0` 保留未优化 IR）
- 汇编：`llc -filetype=asm input.ll -o output.s`
- 目标文件：`llc -filetype=obj input.ll -o output.o`
- 链接：`clang output.o runtime/runtime.c -o program`
- 轻量备选（仅安装 `clang` 时）：`clang -S -emit-llvm -O2 -Wno-override-module -x ir`、`clang -S -Wno-override-module -x ir`、`clang -c -Wno-override-module -x ir`。

## 6. 外部词法规则文件

规则文件位于 `grammar/lexer.rules`：

```text
KW_INT       int
KW_IF        if
KW_ELSE      else
KW_WHILE     while
KW_READ      read
KW_WRITE     write
IDENT        [a-zA-Z_][a-zA-Z0-9_]*
NUMBER       [0-9]+
PLUS         \+
MINUS        -
STAR         \*
SLASH        /
EQ           ==
NE           !=
LE           <=
GE           >=
LT           <
GT           >
ASSIGN       =
SEMICOLON    ;
COMMA        ,
LPAREN       \(
RPAREN       \)
LBRACE       \{
RBRACE       \}
%skip        [ \t\r\n]+
```

每行首个空白分隔名称与其余正则表达式，保留正则内部空白；忽略空行；V1.0 不定义注释语法。`%skip` 表示匹配后不输出 Token。正则支持普通字符、连接、`|`、`*`、`+`、括号、字符集及范围、转义（包括 `\t` `\r` `\n`）；`?` 可选。禁止可匹配空字符串的规则，禁止使用 `EOF` 作为普通规则名。A 自主实现自动机构造算法，不得使用 `std::regex` 替代核心算法。

## 7. 外部语法规则文件

规则文件位于 `grammar/parser.rules`，保留附录文法并统一终结符名称，原 `S -> Program` 由生成器自动增广：

```text
%start Program
Program -> StatementList
StatementList -> Statement StatementList
StatementList -> EPSILON
Statement -> VarDecl
Statement -> AssignStmt
Statement -> IfStmt
Statement -> WhileStmt
Statement -> ReadStmt
Statement -> WriteStmt
Statement -> CompoundStmt
VarDecl -> KW_INT IDENT SEMICOLON
VarDecl -> KW_INT IDENT ASSIGN Expr SEMICOLON
AssignStmt -> IDENT ASSIGN Expr SEMICOLON
CompoundStmt -> LBRACE StatementList RBRACE
IfStmt -> KW_IF LPAREN Expr RPAREN Statement
IfStmt -> KW_IF LPAREN Expr RPAREN Statement KW_ELSE Statement
WhileStmt -> KW_WHILE LPAREN Expr RPAREN Statement
ReadStmt -> KW_READ LPAREN IDENT RPAREN SEMICOLON
WriteStmt -> KW_WRITE LPAREN Expr RPAREN SEMICOLON
Expr -> RelExpr
RelExpr -> AddExpr LT AddExpr
RelExpr -> AddExpr GT AddExpr
RelExpr -> AddExpr EQ AddExpr
RelExpr -> AddExpr NE AddExpr
RelExpr -> AddExpr LE AddExpr
RelExpr -> AddExpr GE AddExpr
RelExpr -> AddExpr
AddExpr -> AddExpr PLUS Term
AddExpr -> AddExpr MINUS Term
AddExpr -> Term
Term -> Term STAR Factor
Term -> Term SLASH Factor
Term -> Factor
Factor -> IDENT
Factor -> NUMBER
Factor -> LPAREN Expr RPAREN
```

每行一条产生式；空行忽略；LHS 集合为非终结符，其余 RHS 符号为终结符（`EPSILON` 除外）。`EPSILON` 必须单独出现，内部用空 RHS 表示；`EOF` 为保留结束符，不出现在用户产生式中。集成阶段通过 `Parser::terminals()` 与 `Lexer::tokenTypes()` 核对文法终结符是否均有对应词法规则（允许词法多出 `COMMA`）。`%start` 恰好一次，须指向已定义非终结符。

悬空 `else` 冲突仅在 `KW_ELSE` 与短 `IfStmt` 归约冲突时选择移进，其他未明确冲突报错；建议在通用 LR(1) 构造器中将冲突消解抽象为可配置策略（或可选规则指令），避免将 `KW_ELSE` 硬编码在核心算法中。AST 归约动作按产生式内容或稳定标识绑定，不依赖文件行号。禁止连续关系比较；加减乘除左结合。

## 8. 语义与运行时契约

V1.0 语义约定（开发前由 C 与 D 共同确认，不静默变更）：

- 类型与常量：32 位有符号整数；字面量常量范围 `0` 至 `INT32_MAX`，超出报错；未初始化变量默认为 `0`。
- 作用域：同域重声明报错，内层可遮蔽外层；使用未声明变量报错；程序及代码块建立作用域，非 `Block` 的 `if`/`else`/`while` 子语句单独建立局部作用域；变量声明的初始化表达式先在原可见环境求值，再引入新变量（无外层同名变量时自引用报错）。
- 运算与条件：关系运算结果为 `0`/`1`，条件非零为真；加减乘按 32 位补码回绕；除法向零截断，除零及 `INT32_MIN / -1` 在运行时报错并终止。
- 语言边界：V1.0 不支持一元负号、注释、数组、函数定义、逻辑运算和取模。

`runtime/runtime.h` 采用 C 兼容 ABI，包含 `<stdint.h>` 并以 `extern "C"` 保护 C++ 调用：

```c
int32_t minic_read(void);
void minic_write(int32_t value);
void minic_division_error(void);
```

对应 LLVM IR 声明：

```llvm
declare i32 @minic_read()
declare void @minic_write(i32)
declare void @minic_division_error() noreturn
```

`minic_read` 从 stdin 读取整数，非法输入或超范围以非零状态退出；`minic_write` 输出十进制整数并换行；`minic_division_error` 向 stderr 输出错误并以非零状态退出，绝不返回。C 生成调用（调用 `noreturn` 函数后紧跟 `unreachable`），D 实现并链接 `runtime.c`。

## 9. CLI 与输出约定

最终 CLI 目标形式：`minic examples/sum_even.mc -O2 -o output/`，支持 `--lexer-rules`、`--parser-rules`（默认指向仓库内 `grammar/`）及可选的生成器中间产物导出参数。退出码 `0` 为成功，非零为失败；默认不自动执行生成的用户程序。

课程必做流程应能独立保存 Token、可视化 AST 和 LLVM IR，优化与机器码生成属于选做：

- 必做产物：`tokens.txt`（A，`type`、转义后的 `lexeme`、`line`、`column`、`offset`）、`ast.dot`（B）、`ast.svg`（D 调用 Graphviz 渲染）、`output.ll`（C）。
- 选做产物：`optimized.ll`、`output.s`、`output.o`（Windows 可用 `.obj`）、`program` 或 `program.exe`（D）。
- 答辩建议展示产物：`nfa.dot`、`dfa.dot`、`min_dfa.dot`、`lr_items.txt`、`lr_table.txt`（通过 `LexerGeneratorOptions::dumpDir` / `ParserGeneratorOptions::dumpDir` 导出）。
- 任意阶段失败时，不得让历史残留产物误充本次成功输出。

## 10. 公共测试与并行开发

端到端样例 `examples/sum_even.mc`（stdin: `10`，stdout: `30` 加换行）：

```c
int n;
int i = 1;
int sum = 0;
read(n);
while (i <= n) {
    if (i - i / 2 * 2 == 0) {
        sum = sum + i;
    } else {
        sum = sum + 0;
    }
    i = i + 1;
}
write(sum);
```

Mock 契约样例（详见 `tests/fixtures/README.md`）：源码 `int a = 10;`（无末尾换行），Token 顺序为 `KW_INT/int/1:1/0`、`IDENT/a/1:5/4`、`ASSIGN/=/1:7/6`、`NUMBER/10/1:9/8`、`SEMICOLON/;/1:11/10`、`EOF/空/1:12/11`；对应 AST 为 `Program -> VarDecl[int] -> Identifier[a], Number[10]`。

核心验收用例矩阵：

| 用例 | 预期 |
|---|---|
| `int a = @;` | 词法错误 |
| `int a = 10` | 语法错误 |
| `int a = 1 < 2 < 3;` | 语法错误 |
| `int a = -1;` | 语法错误 |
| `int a = 2, b = 3;` | 语法错误 |
| `if (1) if (0) write(1); else write(2);` | 输出 2 |
| `a = 10;` | 未声明错误 |
| `int a; int a;` | 重声明错误 |
| `int a = 2147483648;` | 常量范围错误 |
| `int a; write(a);` | 输出 0 |
| `write(10 / 0);` | 运行错误、非零退出 |
| `write(2 + 3 * 4);` | 输出 14 |
| `write(10 - 3 - 2);` | 输出 5 |
| 空源文件 | 成功，无输出 |

并行开发方式：A 使用源码；B 手工构造 Token；C 手工构造 AST；D 使用手工 LLVM IR（如 `tests/fixtures/return_zero.ll`）。各模块不阻塞彼此进度。

## 11. 构建与团队分工

根 `CMakeLists.txt` 定义公共 INTERFACE target `minic_common`（暴露 `include/` 及 C++17），并通过 `add_subdirectory` 引入各模块及测试目录。每位成员只在自己的 `src/<module>/CMakeLists.txt` 与 `tests/<module>/CMakeLists.txt` 中添加源码和单元测试，避免多人并发修改根 `CMakeLists.txt` 产生冲突。基础构建不强制要求安装 LLVM 或 Graphviz。

| 成员 | 负责范围 | 使用的输入契约 |
|---|---|---|
| A | `src/lexer`、`Token`、`lexer.rules`、`tokens.txt` 导出、词法测试 | 正则规则及源码 |
| B | `src/parser`、`AST`、`parser.rules`、AST DOT 导出、语法测试 | Token |
| C | `src/semantic`、`src/irgen`、语义和 IR 测试 | AST |
| D | `src/backend`、`Diagnostic`/`SourceLocation` 格式化、CMake、CLI、`runtime.c`、集成测试 | LLVM IR |

协作规范：

- 公共头文件 `public:` 签名改动需受影响成员共同确认，并通过 PR 合并；内部实现与数据结构由负责人自主设计。
- 推荐基于 `dev` 分支建立 `feature/lexer`、`feature/parser`、`feature/irgen`、`feature/backend` 开发分支，保持真实、连续的 Commit 记录，并留存 Issues、任务拆解与 PR Code Review 记录，用于课程过程管理评估。
- 已锁定跨模块边界：LLVM 17+、Opaque Pointer（`ptr`）与跨平台 `.ll`；后续联调时仅需由 A/D 确认 `tokens.txt` 转义细则，并由 D 准备答辩演示脚本。
