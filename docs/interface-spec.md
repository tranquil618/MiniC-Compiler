# MiniC-Compiler 项目初始化与公共接口规范 V1.0

> 使用方式：将本文交给 Codex，在已经克隆的 MiniC-Compiler 仓库根目录执行。本文是工程骨架与接口设计任务，不是核心算法实现任务。

## 1. 本次任务范围

目标：建立四人可并行开发的 C++ 工程，冻结公共头文件、模块入口、规则文件、运行时 ABI 和测试契约。先检查现有仓库、分支、未提交改动和工具链；保留已有 README、.gitignore 和用户改动，不覆盖无关文件，不自动提交、推送、创建远程分支或安装依赖。完成后给出变更清单、构建验证结果及待确认事项。

课程依据：《编译原理-期末项目(2026)》第 1 页及附录第 4–6 页。必须自主实现词法/语法分析器生成器，而不是仅实现写死的 mini-C 分析器；本次只定义接口、规则及工程结构。老师禁止直接复制粘贴大模型生成的代码，团队应自行审阅、理解并编写正式代码；Codex 不得生成核心算法，不得伪造测试通过或团队贡献。

## 2. 统一技术方案

- C++17、STL、CMake（建议最低 3.16），本地 CLI，无 Web 服务、数据库和 GUI 依赖。
- 词法：Thompson、子集构造、DFA 最小化；语法：LR(1)，核心算法由负责人实现。
- IR 边界为标准 LLVM IR 文本 `.ll`，C 可使用 LLVM C++ API 或文本生成；D 使用 opt、llc、clang。具体 LLVM 版本、目标平台及安装方式待团队验证后锁定，不擅自安装或硬编码本机路径。
- AST 可视化采用 DOT + Graphviz，Graphviz 暂不作为基础构建的硬依赖。
- 命名空间 `minic`；公共头文件 `#include <minic/Token.h>` 风格；使用 `std::unique_ptr` 管理树及分析器对象。
- 各模块独立 CMake target，禁止直接 include 其他模块的 .cpp；编译产物进入 build/、output/，不提交本地生成文件。

## 3. 目录结构

```text
MiniC-Compiler/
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
│   ├── lexer/                 # A
│   ├── parser/                # B
│   ├── semantic/              # C
│   ├── irgen/                 # C
│   ├── backend/               # D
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
│   ├── contract/              # 公共头文件编译检查
│   ├── fixtures/              # mock Token、AST、IR 的说明与样例
│   ├── lexer/
│   ├── parser/
│   ├── semantic/
│   ├── irgen/
│   └── backend/
└── docs/
    └── interface-spec.md
```

空目录可使用 README.md 或 .gitkeep 保留。不要为每种内部数据结构预先建立文件。公共规范可将本文复制到 docs/interface-spec.md，后续由团队共同维护。

## 4. 公共数据契约

下列代码块仅为接口声明设计，不含核心算法。各头文件应有 include guard 或 `#pragma once`，自行包含使用的标准库头文件，并将 C++ 声明置于 `namespace minic` 内。不得依赖偶然的传递 include。

### 4.1 SourceLocation.h

```cpp
struct SourceLocation {
    std::size_t line = 1;
    std::size_t column = 1;
    std::size_t offset = 0;
};
```

行列从 1 开始，offset 从 0 开始，按源文本字节计数；LF 换行，CRLF 视为一次换行，制表符占一个列位置。V1.0 词法仅支持附录 ASCII 字符范围。诊断可复用此结构。

### 4.2 Token.h

```cpp
struct Token {
    std::string type;
    std::string lexeme;
    SourceLocation location;
};
```

类型使用字符串，以支持外部规则扩展，而不是固定枚举。类型名必须与语法规则的终结符一致；EOF 为保留名称。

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

共 25 类实际词法符号，另加 EOF。最长匹配；等长按规则文件先后顺序；跳过空白；成功序列末尾恰好一个 EOF；空源文件也返回 EOF。NUMBER 保留原文，C 负责数值范围检查。COMMA 可识别但当前语法不接受。词法失败返回空序列及 Error。

### 4.3 AST.h

```cpp
enum class ASTNodeType {
    Program, Block, VarDecl, Assign, If, While,
    Read, Write, BinaryExpr, Identifier, Number
};
struct ASTNode {
    ASTNodeType type;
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

可选子节点缺失直接省略，不填 nullptr；其他子节点也不得为空。Program/Block 可为空。表达式只能为 BinaryExpr、Identifier、Number；括号、StatementList、Factor 等不单独成为 AST 节点。Program 位置取首个 token（空程序取 EOF），Block/语句取起始 token，BinaryExpr 取运算符位置，叶节点取对应 token。AST 由 B 构建并转移所有权，C 以 const 引用读取，不修改树。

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

模块向 Diagnostics 追加信息，不清空调用者已有内容；不直接 cout，不以异常作为正常编译失败的控制流。失败须产生 Error；主程序负责格式化输出并停止后续阶段。没有源码位置时使用 nullopt。文件/规则错误的 message 应包含对应路径和行号（如已知）。

## 5. 对外函数签名

每个类放入对应同名头文件。下面是对外契约，内部数据成员由对应负责人决定。生成器头文件可直接包含对应分析器头文件以保证 unique_ptr 类型完整。骨架阶段不要生成伪造成功结果的实现，不要让未实现的 CLI 假装可编译源程序。

### A：词法分析

```cpp
// Lexer.h
class Lexer {
public:
    std::vector<Token> tokenize(const std::string& source,
                                Diagnostics& diagnostics) const;
};
// LexerGenerator.h
class LexerGenerator {
public:
    std::unique_ptr<Lexer> generate(const std::filesystem::path& rulesFile,
                                    Diagnostics& diagnostics);
};
```

### B：语法分析

```cpp
// Parser.h
class Parser {
public:
    ASTPtr parse(const std::vector<Token>& tokens,
                 Diagnostics& diagnostics) const;
    bool exportAST(const ASTNode& root,
                   const std::filesystem::path& outputFile,
                   Diagnostics& diagnostics) const;
};
// ParserGenerator.h
class ParserGenerator {
public:
    std::unique_ptr<Parser> generate(const std::filesystem::path& rulesFile,
                                     Diagnostics& diagnostics);
};
```

生成失败返回 nullptr；parse 失败返回 nullptr，成功返回 Program。通用 LR(1) 表生成和移进归约引擎应与 mini-C 专用 AST 归约动作分离。V1.0 对外 parse 接口面向 mini-C；B 实现时需提供独立的通用 CST 或归约轨迹入口，并用另一套小文法验证生成器与移进归约引擎的可复用性。MiniC AST 仅由 parse 入口构造。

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

先语义检查，后 IR 生成；成功返回 true，失败返回 false 并追加 Error。输出包含 `define i32 @main()` 的合法 LLVM IR，与约定 runtime ABI 一致。无需向 D 暴露 LLVM C++ 对象。

### D：优化与机器码生成

```cpp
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

Backend 负责工具链与 runtime 路径配置（可由 D 增加构造参数/配置对象，不修改上述方法签名），不依赖进程当前目录隐式寻找 runtime。输入输出文件不得同路径覆盖；子进程失败、工具缺失应产生 Error。默认 O2；O0 保留未优化 IR。具体工具参数待版本锁定后验证。

## 6. 外部词法规则文件

创建 `grammar/lexer.rules`，内容如下：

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

每行首个空白分隔名称与其余正则表达式，保留正则内部空白；忽略空行；V1.0 不定义注释语法。%skip 表示匹配后不输出 Token。正则支持普通字符、连接、|、*、+、括号、字符集及范围、转义（包括 \t \r \n）；? 可选。禁止可匹配空字符串的规则，禁止使用 EOF 作为普通规则名。A 自主实现转换算法，不得用 std::regex 替代核心自动机构造。

## 7. 外部语法规则文件

创建 `grammar/parser.rules`，保留附录的语法，仅统一终结符名称，原 S -> Program 由生成器自动增广。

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

每行一条产生式；空行忽略；LHS 集合为非终结符，其余 RHS 符号为终结符（EPSILON 除外）。EPSILON 必须单独出现，内部用空 RHS 表示；EOF 为保留结束符，不出现在用户产生式中。集成时检查语法终结符是否均有对应词法规则（允许词法多出 COMMA）。%start 恰好一次，须指向已定义非终结符。悬空 else 冲突仅在 KW_ELSE 与短 IfStmt 归约冲突时选择移进；其他未明确冲突报错。AST 归约动作按产生式内容或稳定标识绑定，不依赖文件行号。禁止连续关系比较；加减乘除左结合。

## 8. 语义与运行时契约

附录没有完整语义规范，以下为团队拟定的 V1.0 默认，须共同确认：32 位有符号整数；常量 0 至 INT32_MAX，超出报错；未初始化变量为 0；同域重声明报错，内层可遮蔽；未声明变量报错；程序及块有作用域，非 Block 的 if/else/while 子语句单独建立局部作用域；声明初始化表达式先在原可见环境求值，再引入新变量（无外层同名时自引用报错）。关系结果 0/1，条件非零为真；加减乘按 32 位回绕；除法向零截断，除零和 INT32_MIN/-1 运行时报错。无一元负号、注释、数组、函数定义、逻辑运算和取模。后续 C 与 D 共同确认上述边界，不静默变更。

`runtime/runtime.h` 采用 C 兼容 ABI，包含 `<stdint.h>` 并以 `extern "C"` 条件保护 C++ 调用；本次只声明，不实现 runtime.c。

```c
int32_t minic_read(void);
void minic_write(int32_t value);
void minic_division_error(void);
```

对应 LLVM IR：

```llvm
declare i32 @minic_read()
declare void @minic_write(i32)
declare void @minic_division_error() noreturn
```

read 从 stdin 读取整数，非法输入/超范围以非零状态退出；write 输出十进制整数并换行；division_error 输出到 stderr 并非零退出，绝不返回。C 生成调用，D 实现与链接 runtime。若 IR 对 division_error 声明 noreturn，则调用后使用 unreachable。

## 9. CLI 与输出约定

最终目标（本次不实现完整流程）：`minic examples/sum_even.mc -O2 -o output/`，可指定 `--lexer-rules` 和 `--parser-rules`，默认规则路径为仓库内 grammar/（从其他目录运行时由 D 明确处理）。退出码 0 为成功，非零为失败。默认不自动执行用户生成的程序。

课程必做流程应能独立保存 Token、可视化 AST 和 LLVM IR。优化与机器码生成属于选做。

产物：tokens.txt（A，type、转义后的 lexeme、line、column、offset），ast.dot（B），ast.svg（D 渲染），output.ll（C），optimized.ll、output.s、output.o（Windows 可用 .obj）、program 或 program.exe（D）。nfa.dot、dfa.dot、min_dfa.dot、lr_items.txt、lr_table.txt 为建议展示产物。失败不得将陈旧产物误认为本次成功结果。

## 10. 公共测试与并行开发

创建 examples/sum_even.mc：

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

stdin: 10；stdout: 30 加换行。

Mock 契约样例：源码 `int a = 10;`（无末尾换行），Token 顺序：KW_INT/int/1:1/0，IDENT/a/1:5/4，ASSIGN/=/1:7/6，NUMBER/10/1:9/8，SEMICOLON/;/1:11/10，EOF/空/1:12/11。AST 为 Program → VarDecl[int] → Identifier[a], Number[10]。在 tests/fixtures/README.md 记录这些样例及预期；可另提供团队审阅的简单合法 IR 样例（只包含 main 返回 0），不代替实际 IR 生成算法。

| 用例 | 预期 |
|---|---|
| int a = @; | 词法错误 |
| int a = 10 | 语法错误 |
| int a = 1 < 2 < 3; | 语法错误 |
| int a = -1; | 语法错误 |
| int a = 2, b = 3; | 语法错误 |
| if (1) if (0) write(1); else write(2); | 输出 2 |
| a = 10; | 未声明错误 |
| int a; int a; | 重声明错误 |
| int a = 2147483648; | 常量范围错误 |
| int a; write(a); | 输出 0 |
| write(10 / 0); | 运行错误、非零退出 |
| write(2 + 3 * 4); | 输出 14 |
| write(10 - 3 - 2); | 输出 5 |
| 空源文件 | 成功，无输出 |

A 使用源码；B 手工构造 Token；C 手工构造 AST；D 使用手工 LLVM IR。各模块不必等待上游。骨架阶段只做 header smoke test，不假装上述功能用例已通过。

## 11. 构建与分工

CMake 建立公共 INTERFACE target `minic_common`，暴露 include/ 及 C++17；为 `minic_lexer`、`minic_parser`、`minic_semantic`、`minic_irgen`、`minic_backend` 预留独立 target（骨架阶段可用 INTERFACE target，实际 .cpp 加入时由负责人改为库 target）。建立 `minic` CLI 骨架，只允许展示未实现状态或帮助信息，禁止调用尚无定义的函数造成链接失败。CTest 建立独立公共头文件编译检查（每个头文件独立包含，必要时加简单类型检查，不调用未实现方法）。骨架默认不要求 LLVM、Graphviz 已安装。

| 成员 | 负责范围 | 使用的输入契约 |
|---|---|---|
| A | lexer、Token、lexer.rules、词法测试 | 正则规则及源码 |
| B | parser、AST、parser.rules、AST DOT、语法测试 | Token |
| C | semantic、irgen、语义和 IR 测试 | AST |
| D | Backend、Diagnostic/SourceLocation、CMake、CLI、runtime、集成测试 | IR |

公共接口改动需要受影响成员同意，通过 PR 合并；成员负责各自模块的测试与文档；内部算法结构自由设计。建议从 dev 建立 feature/lexer、feature/parser、feature/irgen、feature/backend；本次 Codex 不自动操作远程。记录 Issues、真实连续 Commit 和 PR 审查，用于课程过程评分。

## 12. Codex 验收及输出

1. 核对目录及文件，确保公共头文件各自自包含且签名、命名、所有权与本文一致。
2. 检查 lexer.rules 与 parser.rules 的符号一致性；不实现生成算法。
3. 如果本机已有 CMake 和编译器，实际执行：
   ```sh
   cmake -S . -B build
   cmake --build build --config Debug
   ctest --test-dir build -C Debug --output-on-failure
   ```
   如缺依赖，报告具体阻塞，不自动安装、不声称通过。检查 git diff 和 git status。
4. README 写明项目目标、构建方法、当前仅为骨架、分工和规范文档路径；更新 .gitignore 覆盖 build/、output/、IDE 本地缓存，保留已有条目。
5. 最终反馈新增/修改文件、实际执行命令及结果、尚未实现部分、待团队决定的 LLVM 版本与语义规则。不要自动 git commit/push。

建议由团队自行审核并提交：`chore: initialize C++ project structure`、`docs: define compiler interface specification`、`chore: add Mini-C grammar and test fixtures`。不得虚构贡献记录。公共接口审核通过后四人立即并行开发。
