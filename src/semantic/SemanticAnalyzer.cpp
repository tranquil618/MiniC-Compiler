#include <minic/SemanticAnalyzer.h>

#include <charconv>
#include <cstdint>
#include <limits>
#include <string>
#include <unordered_set>
#include <vector>

namespace minic {
namespace {

// 栈顶是当前作用域，每层只记录在这一层声明的变量名。
using ScopeStack = std::vector<std::unordered_set<std::string>>;

bool reportError(Diagnostics& diagnostics, const ASTNode& node, const std::string& message) {
    diagnostics.push_back({
        CompileStage::Semantic,
        Severity::Error,
        message,
        node.location
    });
    return false;
}

bool analyzeExpression(const ASTNode& node, const ScopeStack& scopes, Diagnostics& diagnostics) {
    switch (node.type) {
    case ASTNodeType::Identifier:
        // 先查当前层，再逐层向外查。第一次找到的声明就是此处名称的绑定。
        for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope) {
            if (scope->count(node.value) != 0) {
                return true;
            }
        }
        return reportError(diagnostics, node, "Use of undeclared variable '" + node.value + "'");

    case ASTNodeType::Number: {
        // 字面量是非负十进制数。检查完整原文，并确认它可用有符号 i32 表示。
        std::uint32_t value = 0;
        const char* end = node.value.data() + node.value.size();
        const auto result = std::from_chars(node.value.data(), end, value);
        if (result.ec != std::errc{} || result.ptr != end ||
            value > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())) {
            return reportError(diagnostics, node, "Integer literal is outside the supported range");
        }
        return true;
    }

    case ASTNodeType::BinaryExpr:
        // 按 AST 中的左右顺序检查两个操作数，表达式的实际求值留给 IR 生成。
        if (node.children.size() != 2 || !node.children[0] || !node.children[1]) {
            return reportError(diagnostics, node, "Binary expression requires two operands");
        }
        return analyzeExpression(*node.children[0], scopes, diagnostics) &&
               analyzeExpression(*node.children[1], scopes, diagnostics);

    default:
        return reportError(diagnostics, node, "Expected an expression");
    }
}

bool analyzeStatement(const ASTNode& node, ScopeStack& scopes, Diagnostics& diagnostics);

bool analyzeScope(const ASTNode& node, ScopeStack& scopes, Diagnostics& diagnostics) {
    scopes.emplace_back();
    bool success = true;
    for (const auto& statement : node.children) {
        if (!statement) {
            success = reportError(diagnostics, node, "Missing statement in scope");
            break;
        }
        if (!analyzeStatement(*statement, scopes, diagnostics)) {
            success = false;
            break;
        }
    }
    // 无论分析成功还是报错，退出这个块时都撤销本层的声明。
    scopes.pop_back();
    return success;
}

bool analyzeControlledStatement(const ASTNode& node, ScopeStack& scopes, Diagnostics& diagnostics) {
    if (node.type == ASTNodeType::Block) {
        return analyzeScope(node, scopes, diagnostics);
    }

    // 没有大括号的分支或循环体也有自己的作用域，退出后局部声明立即失效。
    scopes.emplace_back();
    const bool success = analyzeStatement(node, scopes, diagnostics);
    scopes.pop_back();
    return success;
}

bool analyzeDeclaration(const ASTNode& node, ScopeStack& scopes, Diagnostics& diagnostics) {
    if (node.children.empty() || !node.children.front() ||
        node.children.front()->type != ASTNodeType::Identifier) {
        return reportError(diagnostics, node, "Variable declaration requires an identifier");
    }

    const ASTNode& identifier = *node.children.front();
    auto& currentScope = scopes.back();
    if (currentScope.count(identifier.value) != 0) {
        return reportError(diagnostics, identifier,
                           "Redeclaration of variable '" + identifier.value + "'");
    }
    if (node.children.size() > 2 || (node.children.size() == 2 && !node.children[1])) {
        return reportError(diagnostics, node, "Invalid variable initializer");
    }

    // 先在旧环境检查初始化式。例如内层 int a = a; 只能引用已有的外层 a。
    if (node.children.size() == 2 &&
        !analyzeExpression(*node.children[1], scopes, diagnostics)) {
        return false;
    }

    currentScope.insert(identifier.value);
    return true;
}

bool analyzeStatement(const ASTNode& node, ScopeStack& scopes, Diagnostics& diagnostics) {
    switch (node.type) {
    case ASTNodeType::Block:
        return analyzeScope(node, scopes, diagnostics);

    case ASTNodeType::VarDecl:
        return analyzeDeclaration(node, scopes, diagnostics);

    case ASTNodeType::Assign:
        if (node.children.size() != 2 || !node.children[0] || !node.children[1] ||
            node.children[0]->type != ASTNodeType::Identifier) {
            return reportError(diagnostics, node, "Assignment requires a target variable and a value");
        }
        // 左侧必须绑定到已声明的变量，右侧可以是任意合法表达式。
        return analyzeExpression(*node.children[0], scopes, diagnostics) &&
               analyzeExpression(*node.children[1], scopes, diagnostics);

    case ASTNodeType::Read:
        if (node.children.size() != 1 || !node.children[0] ||
            node.children[0]->type != ASTNodeType::Identifier) {
            return reportError(diagnostics, node, "Read requires a target variable");
        }
        // read 把输入写入变量，沿用赋值左侧的名字查找规则。
        return analyzeExpression(*node.children[0], scopes, diagnostics);

    case ASTNodeType::Write:
        if (node.children.size() != 1 || !node.children[0]) {
            return reportError(diagnostics, node, "Write requires an expression");
        }
        return analyzeExpression(*node.children[0], scopes, diagnostics);

    case ASTNodeType::If:
        if (node.children.size() < 2 || node.children.size() > 3 ||
            !node.children[0] || !node.children[1] ||
            (node.children.size() == 3 && !node.children[2])) {
            return reportError(diagnostics, node, "If requires a condition and a then branch");
        }
        // 条件在外层检查。两个分支各自进出作用域，即使条件是常量也要检查两个分支。
        return analyzeExpression(*node.children[0], scopes, diagnostics) &&
               analyzeControlledStatement(*node.children[1], scopes, diagnostics) &&
               (node.children.size() == 2 ||
                analyzeControlledStatement(*node.children[2], scopes, diagnostics));

    case ASTNodeType::While:
        if (node.children.size() != 2 || !node.children[0] || !node.children[1]) {
            return reportError(diagnostics, node, "While requires a condition and a body");
        }
        return analyzeExpression(*node.children[0], scopes, diagnostics) &&
               analyzeControlledStatement(*node.children[1], scopes, diagnostics);

    default:
        return reportError(diagnostics, node, "Expected a statement");
    }
}

} // namespace

bool SemanticAnalyzer::analyze(const ASTNode& root, Diagnostics& diagnostics) {
    if (root.type != ASTNodeType::Program) {
        return reportError(diagnostics, root, "Semantic analysis requires a Program root");
    }

    ScopeStack scopes;
    return analyzeScope(root, scopes, diagnostics);
}

} // namespace minic
