# 联调样例

Mock 契约样例：源码 `int a = 10;`（无末尾换行），Token 顺序：KW_INT/int/1:1/0，IDENT/a/1:5/4，ASSIGN/=/1:7/6，NUMBER/10/1:9/8，SEMICOLON/;/1:11/10，EOF/空/1:12/11。AST 为 Program → VarDecl[int] → Identifier[a], Number[10]。

后端工具链可使用 [return_zero.ll](return_zero.ll)。端到端示例 [sum_even.mc](../../examples/sum_even.mc) 的预期结果为输入 10，输出 30 加换行。
