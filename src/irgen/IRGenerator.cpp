#include <minic/IRGenerator.h>

#include <charconv>
#include <cstdint>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

namespace minic {
namespace {

class FunctionIR {
public:
    explicit FunctionIR(Diagnostics& diagnostics) : diagnostics_(diagnostics) {}

    bool emitProgram(const ASTNode& root) {
        if (root.type != ASTNodeType::Program) {
            return reportError(root, "IR generation requires a Program root");
        }
        return emitScope(root);
    }

    void writeTo(std::ostream& output) const {
        // 只声明本次程序调用的运行时函数，签名与 runtime.h 的 C ABI 一致。
        if (usesRead_) {
            output << "declare i32 @minic_read()\n";
        }
        if (usesWrite_) {
            output << "declare void @minic_write(i32)\n";
        }
        if (usesDivision_) {
            output << "declare void @minic_division_error() noreturn\n";
        }
        // 槽位统一写在 entry，初始化指令仍按源码顺序写入函数体。
        output << "define i32 @main() {\nentry:\n"
               << allocations_ << instructions_ << "  ret i32 0\n}\n";
    }

private:
    bool reportError(const ASTNode& node, const std::string& message) {
        diagnostics_.push_back({CompileStage::IRGeneration, Severity::Error, message, node.location});
        return false;
    }

    bool emitScope(const ASTNode& scope) {
        scopes_.emplace_back();
        bool success = true;
        for (const auto& statement : scope.children) {
            if (!statement) {
                success = reportError(scope, "Missing statement in scope");
                break;
            }
            if (!emitStatement(*statement)) {
                success = false;
                break;
            }
        }
        scopes_.pop_back();
        return success;
    }

    std::optional<std::string> findSlot(const ASTNode& identifier) {
        // 同名变量可以拥有不同槽位，引用最近一层可见的声明。
        for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
            const auto binding = scope->find(identifier.value);
            if (binding != scope->end()) {
                return binding->second;
            }
        }
        reportError(identifier, "No storage for variable '" + identifier.value + "'");
        return std::nullopt;
    }

    std::optional<std::string> emitExpression(const ASTNode& node) {
        if (node.type == ASTNodeType::Identifier) {
            const auto slot = findSlot(node);
            if (!slot) {
                return std::nullopt;
            }
            return emitValueInstruction("load i32, ptr " + *slot + ", align 4");
        }
        if (node.type == ASTNodeType::Number) {
            std::uint32_t value = 0;
            const char* end = node.value.data() + node.value.size();
            const auto result = std::from_chars(node.value.data(), end, value);
            if (result.ec == std::errc{} && result.ptr == end &&
                value <= static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())) {
                return std::to_string(value);
            }
            reportError(node, "Integer literal is outside the supported range");
            return std::nullopt;
        }
        if (node.type == ASTNodeType::BinaryExpr) {
            return emitBinaryExpression(node);
        }
        reportError(node, "Expression is not supported by IR generation yet");
        return std::nullopt;
    }

    std::string emitValueInstruction(const std::string& instruction) {
        const std::string value = "%tmp." + std::to_string(nextTemporary_++);
        instructions_ += "  " + value + " = " + instruction + "\n";
        return value;
    }

    std::optional<std::string> emitBinaryExpression(const ASTNode& node) {
        if (node.children.size() != 2 || !node.children[0] || !node.children[1]) {
            reportError(node, "Binary expression requires two operands");
            return std::nullopt;
        }

        struct Operation {
            std::string instruction;
            bool isComparison;
        };
        // mini-C 的整数比较使用有符号关系。加减乘保留 i32 回绕语义。
        static const std::unordered_map<std::string, Operation> operations{
            {"+", {"add", false}}, {"-", {"sub", false}}, {"*", {"mul", false}},
            {"==", {"icmp eq", true}}, {"!=", {"icmp ne", true}}, {"<", {"icmp slt", true}},
            {"<=", {"icmp sle", true}}, {">", {"icmp sgt", true}}, {">=", {"icmp sge", true}},
        };
        const auto operation = operations.find(node.value);
        const bool isDivision = node.value == "/";
        if (operation == operations.end() && !isDivision) {
            reportError(node, "Binary operator is not supported by IR generation yet: " + node.value);
            return std::nullopt;
        }

        // 先生成子表达式，再使用它们返回的常量或临时值生成父表达式。
        const auto left = emitExpression(*node.children[0]);
        if (!left) {
            return std::nullopt;
        }
        const auto right = emitExpression(*node.children[1]);
        if (!right) {
            return std::nullopt;
        }
        if (isDivision) {
            return emitDivision(*left, *right);
        }
        const std::string result =
            emitValueInstruction(operation->second.instruction + " i32 " + *left + ", " + *right);
        if (operation->second.isComparison) {
            // LLVM 比较得到 i1，mini-C 可以把比较结果当作整数 0 或 1 使用。
            return emitValueInstruction("zext i1 " + result + " to i32");
        }
        return result;
    }

    std::string emitDivision(const std::string& left, const std::string& right) {
        usesDivision_ = true;
        // 两种错误都必须在执行 sdiv 之前拦住：除数为零，或最小整数除以 -1。
        const auto isZero = emitValueInstruction("icmp eq i32 " + right + ", 0");
        const auto isMinimum = emitValueInstruction("icmp eq i32 " + left + ", -2147483648");
        const auto isNegativeOne = emitValueInstruction("icmp eq i32 " + right + ", -1");
        const auto overflows = emitValueInstruction("and i1 " + isMinimum + ", " + isNegativeOne);
        const auto hasError = emitValueInstruction("or i1 " + isZero + ", " + overflows);
        const auto errorLabel = newLabel("div.error");
        const auto validLabel = newLabel("div.valid");
        emitBranch(hasError, errorLabel, validLabel);

        beginBlock(errorLabel);
        instructions_ += "  call void @minic_division_error()\n  unreachable\n";
        // 错误块不会返回。外层表达式或条件从正常块继续使用除法结果。
        beginBlock(validLabel);
        return emitValueInstruction("sdiv i32 " + left + ", " + right);
    }

    void emitStore(const std::string& value, const std::string& slot) {
        instructions_ += "  store i32 " + value + ", ptr " + slot + ", align 4\n";
    }

    bool emitDeclaration(const ASTNode& node) {
        if (node.children.empty() || node.children.size() > 2 || !node.children[0] ||
            node.children[0]->type != ASTNodeType::Identifier ||
            (node.children.size() == 2 && !node.children[1])) {
            return reportError(node, "Invalid variable declaration");
        }

        const auto& identifier = *node.children[0];
        auto& scope = scopes_.back();
        if (scope.count(identifier.value) != 0) {
            return reportError(identifier, "Variable already has a slot in this scope");
        }

        // 先求初始化值再登记新槽位，内层 int a = a; 会从外层槽位读取。
        std::optional<std::string> value = "0";
        if (node.children.size() == 2) {
            value = emitExpression(*node.children[1]);
            if (!value) {
                return false;
            }
        }

        const std::string slot = "%var." + std::to_string(nextSlot_++);
        allocations_ += "  " + slot + " = alloca i32, align 4\n";
        scope.emplace(identifier.value, slot);
        emitStore(*value, slot);
        return true;
    }

    bool emitAssignment(const ASTNode& node) {
        if (node.children.size() != 2 || !node.children[0] || !node.children[1] ||
            node.children[0]->type != ASTNodeType::Identifier) {
            return reportError(node, "Assignment requires a target variable and a value");
        }
        const auto slot = findSlot(*node.children[0]);
        if (!slot) {
            return false;
        }
        const auto value = emitExpression(*node.children[1]);
        if (!value) {
            return false;
        }
        emitStore(*value, *slot);
        return true;
    }

    bool emitRead(const ASTNode& node) {
        if (node.children.size() != 1 || !node.children[0] ||
            node.children[0]->type != ASTNodeType::Identifier) {
            return reportError(node, "Read requires a target variable");
        }
        const auto slot = findSlot(*node.children[0]);
        if (!slot) {
            return false;
        }
        // 运行时返回读入的整数，再由生成的 store 更新目标变量。
        usesRead_ = true;
        const auto value = emitValueInstruction("call i32 @minic_read()");
        emitStore(value, *slot);
        return true;
    }

    bool emitWrite(const ASTNode& node) {
        if (node.children.size() != 1 || !node.children[0]) {
            return reportError(node, "Write requires an expression");
        }
        const auto value = emitExpression(*node.children[0]);
        if (!value) {
            return false;
        }
        usesWrite_ = true;
        instructions_ += "  call void @minic_write(i32 " + *value + ")\n";
        return true;
    }

    std::string newLabel(const std::string& prefix) {
        return prefix + "." + std::to_string(nextLabel_++);
    }

    void beginBlock(const std::string& label) {
        instructions_ += label + ":\n";
    }

    void emitJump(const std::string& target) {
        instructions_ += "  br label %" + target + "\n";
    }

    void emitBranch(const std::string& condition, const std::string& yes, const std::string& no) {
        instructions_ += "  br i1 " + condition + ", label %" + yes + ", label %" + no + "\n";
    }

    std::optional<std::string> emitCondition(const ASTNode& node) {
        const auto value = emitExpression(node);
        if (!value) {
            return std::nullopt;
        }
        // mini-C 的条件以任意非零整数为真，LLVM 的条件跳转使用 i1。
        return emitValueInstruction("icmp ne i32 " + *value + ", 0");
    }

    bool emitControlledStatement(const ASTNode& node) {
        if (node.type == ASTNodeType::Block) {
            return emitScope(node);
        }
        // 单条分支或循环体也有自己的局部作用域，与语义分析使用相同规则。
        scopes_.emplace_back();
        const bool success = emitStatement(node);
        scopes_.pop_back();
        return success;
    }

    bool emitIf(const ASTNode& node) {
        if (node.children.size() < 2 || node.children.size() > 3 ||
            !node.children[0] || !node.children[1] ||
            (node.children.size() == 3 && !node.children[2])) {
            return reportError(node, "If requires a condition and a then branch");
        }
        const auto condition = emitCondition(*node.children[0]);
        if (!condition) {
            return false;
        }
        const auto thenLabel = newLabel("if.then");
        const auto endLabel = newLabel("if.end");
        const bool hasElse = node.children.size() == 3;
        const auto elseLabel = hasElse ? newLabel("if.else") : endLabel;
        emitBranch(*condition, thenLabel, elseLabel);

        beginBlock(thenLabel);
        if (!emitControlledStatement(*node.children[1])) {
            return false;
        }
        // 嵌套语句会留下自己的汇合块，从实际结束的位置跳到外层汇合块。
        emitJump(endLabel);

        if (hasElse) {
            beginBlock(elseLabel);
            if (!emitControlledStatement(*node.children[2])) {
                return false;
            }
            emitJump(endLabel);
        }
        beginBlock(endLabel);
        return true;
    }

    bool emitWhile(const ASTNode& node) {
        if (node.children.size() != 2 || !node.children[0] || !node.children[1]) {
            return reportError(node, "While requires a condition and a body");
        }
        const auto conditionLabel = newLabel("while.cond");
        const auto bodyLabel = newLabel("while.body");
        const auto endLabel = newLabel("while.end");

        emitJump(conditionLabel);
        beginBlock(conditionLabel);
        const auto condition = emitCondition(*node.children[0]);
        if (!condition) {
            return false;
        }
        emitBranch(*condition, bodyLabel, endLabel);

        beginBlock(bodyLabel);
        if (!emitControlledStatement(*node.children[1])) {
            return false;
        }
        // 循环体结束后回到条件块，每轮都重新读取变量并计算条件。
        emitJump(conditionLabel);
        beginBlock(endLabel);
        return true;
    }

    bool emitStatement(const ASTNode& node) {
        switch (node.type) {
        case ASTNodeType::Block:
            return emitScope(node);
        case ASTNodeType::VarDecl:
            return emitDeclaration(node);
        case ASTNodeType::Assign:
            return emitAssignment(node);
        case ASTNodeType::Read:
            return emitRead(node);
        case ASTNodeType::Write:
            return emitWrite(node);
        case ASTNodeType::If:
            return emitIf(node);
        case ASTNodeType::While:
            return emitWhile(node);
        default:
            return reportError(node, "Statement is not supported by IR generation yet");
        }
    }

    Diagnostics& diagnostics_;
    std::vector<std::unordered_map<std::string, std::string>> scopes_;
    std::string allocations_;
    std::string instructions_;
    std::size_t nextSlot_ = 0;
    std::size_t nextTemporary_ = 0;
    std::size_t nextLabel_ = 0;
    bool usesRead_ = false;
    bool usesWrite_ = false;
    bool usesDivision_ = false;
};

} // namespace

bool IRGenerator::generate(const ASTNode& root,
                           const std::filesystem::path& outputFile,
                           Diagnostics& diagnostics) {
    // 生成成功后才打开输出文件，避免遍历失败时覆盖已有文件。
    FunctionIR function(diagnostics);
    if (!function.emitProgram(root)) {
        return false;
    }

    const auto parent = outputFile.parent_path();
    if (!parent.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            diagnostics.push_back({
                CompileStage::IRGeneration,
                Severity::Error,
                "Could not create IR output directory: " + parent.u8string() + ": " + ec.message(),
                std::nullopt
            });
            return false;
        }
    }

    std::ofstream output(outputFile, std::ios::binary);
    if (!output) {
        diagnostics.push_back({
            CompileStage::IRGeneration,
            Severity::Error,
            "Could not open IR output file: " + outputFile.u8string(),
            std::nullopt
        });
        return false;
    }

    function.writeTo(output);
    output.close();
    if (!output) {
        diagnostics.push_back({
            CompileStage::IRGeneration,
            Severity::Error,
            "Could not write IR output file: " + outputFile.u8string(),
            std::nullopt
        });
        return false;
    }

    return true;
}

} // namespace minic
