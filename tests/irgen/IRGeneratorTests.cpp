#include <minic/IRGenerator.h>

#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>
#include <utility>

namespace {

minic::ASTPtr makeNode(minic::ASTNodeType type, std::string value = {}) {
    auto node = std::make_unique<minic::ASTNode>();
    node->type = type;
    node->value = std::move(value);
    return node;
}

std::string readIR(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

minic::ASTPtr makeBinary(std::string op, minic::ASTPtr left, minic::ASTPtr right) {
    auto expression = makeNode(minic::ASTNodeType::BinaryExpr, std::move(op));
    expression->children.push_back(std::move(left));
    expression->children.push_back(std::move(right));
    return expression;
}

void addInitializedDeclaration(minic::ASTNode& program, std::string name, minic::ASTPtr value) {
    auto declaration = makeNode(minic::ASTNodeType::VarDecl, "int");
    declaration->children.push_back(makeNode(minic::ASTNodeType::Identifier, std::move(name)));
    declaration->children.push_back(std::move(value));
    program.children.push_back(std::move(declaration));
}

minic::ASTPtr makeAssignment(std::string name, std::string number) {
    auto assignment = makeNode(minic::ASTNodeType::Assign);
    assignment->children.push_back(makeNode(minic::ASTNodeType::Identifier, std::move(name)));
    assignment->children.push_back(makeNode(minic::ASTNodeType::Number, std::move(number)));
    return assignment;
}

} // namespace

int main() {
    using minic::ASTNodeType;
    minic::ASTNode program;
    const std::filesystem::path outputPath = "empty_program.ll";
    minic::Diagnostics diagnostics;
    minic::IRGenerator generator;

    if (!generator.generate(program, outputPath, diagnostics) || !diagnostics.empty()) {
        std::cerr << "An empty Program should produce an IR file without diagnostics\n";
        return 1;
    }

    if (readIR(outputPath) != "define i32 @main() {\nentry:\n  ret i32 0\n}\n") {
        std::cerr << "The empty Program should produce a main function that returns zero\n";
        return 1;
    }

    auto outerDeclaration = makeNode(ASTNodeType::VarDecl, "int");
    outerDeclaration->children.push_back(makeNode(ASTNodeType::Identifier, "a"));
    program.children.push_back(std::move(outerDeclaration));

    auto innerDeclaration = makeNode(ASTNodeType::VarDecl, "int");
    innerDeclaration->children.push_back(makeNode(ASTNodeType::Identifier, "a"));
    innerDeclaration->children.push_back(makeNode(ASTNodeType::Identifier, "a"));
    auto innerAssignment = makeNode(ASTNodeType::Assign);
    innerAssignment->children.push_back(makeNode(ASTNodeType::Identifier, "a"));
    innerAssignment->children.push_back(makeNode(ASTNodeType::Number, "007"));
    auto block = makeNode(ASTNodeType::Block);
    block->children.push_back(std::move(innerDeclaration));
    block->children.push_back(std::move(innerAssignment));
    program.children.push_back(std::move(block));

    auto outerAssignment = makeNode(ASTNodeType::Assign);
    outerAssignment->children.push_back(makeNode(ASTNodeType::Identifier, "a"));
    outerAssignment->children.push_back(makeNode(ASTNodeType::Identifier, "a"));
    program.children.push_back(std::move(outerAssignment));

    const std::filesystem::path variablesPath = "variable_slots.ll";
    if (!generator.generate(program, variablesPath, diagnostics) || !diagnostics.empty()) {
        std::cerr << "Declarations and assignments should generate IR\n";
        return 1;
    }

    const std::string expected =
        "define i32 @main() {\n"
        "entry:\n"
        "  %var.0 = alloca i32, align 4\n"
        "  %var.1 = alloca i32, align 4\n"
        "  store i32 0, ptr %var.0, align 4\n"
        "  %tmp.0 = load i32, ptr %var.0, align 4\n"
        "  store i32 %tmp.0, ptr %var.1, align 4\n"
        "  store i32 7, ptr %var.1, align 4\n"
        "  %tmp.1 = load i32, ptr %var.0, align 4\n"
        "  store i32 %tmp.1, ptr %var.0, align 4\n"
        "  ret i32 0\n"
        "}\n";
    if (readIR(variablesPath) != expected) {
        std::cerr << "The inner declaration should read the outer slot and write its own slot\n";
        return 1;
    }

    minic::ASTNode expressionProgram;
    auto product = makeBinary("*", makeNode(ASTNodeType::Number, "3"), makeNode(ASTNodeType::Number, "4"));
    auto sum = makeBinary("+", makeNode(ASTNodeType::Number, "2"), std::move(product));
    addInitializedDeclaration(expressionProgram, "a",
                              makeBinary("-", std::move(sum), makeNode(ASTNodeType::Number, "5")));

    const std::pair<const char*, const char*> predicates[] = {
        {"==", "eq"}, {"!=", "ne"}, {"<", "slt"}, {"<=", "sle"}, {">", "sgt"}, {">=", "sge"}
    };
    for (const auto& [op, predicate] : predicates) {
        addInitializedDeclaration(
            expressionProgram, predicate,
            makeBinary(op, makeNode(ASTNodeType::Identifier, "a"), makeNode(ASTNodeType::Number, "9")));
    }

    const std::filesystem::path expressionsPath = "expressions.ll";
    if (!generator.generate(expressionProgram, expressionsPath, diagnostics) || !diagnostics.empty()) {
        std::cerr << "Binary expressions should generate IR\n";
        return 1;
    }
    const std::string expressions = readIR(expressionsPath);
    if (expressions.find("  %tmp.0 = mul i32 3, 4\n"
                         "  %tmp.1 = add i32 2, %tmp.0\n"
                         "  %tmp.2 = sub i32 %tmp.1, 5\n"
                         "  store i32 %tmp.2, ptr %var.0, align 4\n") == std::string::npos) {
        std::cerr << "Arithmetic instructions should follow the AST evaluation order\n";
        return 1;
    }
    std::size_t temporary = 3;
    std::size_t slot = 1;
    for (const auto& entry : predicates) {
        const auto left = "%tmp." + std::to_string(temporary++);
        const auto comparison = "%tmp." + std::to_string(temporary++);
        const auto result = "%tmp." + std::to_string(temporary++);
        const std::string instructions =
            "  " + left + " = load i32, ptr %var.0, align 4\n" +
            "  " + comparison + " = icmp " + entry.second + " i32 " + left + ", 9\n" +
            "  " + result + " = zext i1 " + comparison + " to i32\n" +
            "  store i32 " + result + ", ptr %var." + std::to_string(slot++) + ", align 4\n";
        if (expressions.find(instructions) == std::string::npos) {
            std::cerr << "A comparison should produce the expected i32 value: " << entry.first << '\n';
            return 1;
        }
    }

    minic::ASTNode controlProgram;
    addInitializedDeclaration(controlProgram, "a", makeNode(ASTNodeType::Number, "2"));
    auto loopBody = makeNode(ASTNodeType::Block);
    addInitializedDeclaration(*loopBody, "b", makeNode(ASTNodeType::Number, "1"));

    auto innerIf = makeNode(ASTNodeType::If);
    innerIf->children.push_back(makeNode(ASTNodeType::Identifier, "b"));
    innerIf->children.push_back(makeAssignment("a", "0"));
    auto outerIf = makeNode(ASTNodeType::If);
    outerIf->children.push_back(makeNode(ASTNodeType::Identifier, "a"));
    outerIf->children.push_back(std::move(innerIf));
    outerIf->children.push_back(makeAssignment("a", "0"));
    loopBody->children.push_back(std::move(outerIf));

    auto loop = makeNode(ASTNodeType::While);
    loop->children.push_back(makeNode(ASTNodeType::Identifier, "a"));
    loop->children.push_back(std::move(loopBody));
    controlProgram.children.push_back(std::move(loop));

    const std::filesystem::path controlPath = "control_flow.ll";
    if (!generator.generate(controlProgram, controlPath, diagnostics) || !diagnostics.empty()) {
        std::cerr << "Nested if and while statements should generate IR\n";
        return 1;
    }
    const std::string controlIR = readIR(controlPath);
    const std::string expectedControl =
        "define i32 @main() {\n"
        "entry:\n"
        "  %var.0 = alloca i32, align 4\n"
        "  %var.1 = alloca i32, align 4\n"
        "  store i32 2, ptr %var.0, align 4\n"
        "  br label %while.cond.0\n"
        "while.cond.0:\n"
        "  %tmp.0 = load i32, ptr %var.0, align 4\n"
        "  %tmp.1 = icmp ne i32 %tmp.0, 0\n"
        "  br i1 %tmp.1, label %while.body.1, label %while.end.2\n"
        "while.body.1:\n"
        "  store i32 1, ptr %var.1, align 4\n"
        "  %tmp.2 = load i32, ptr %var.0, align 4\n"
        "  %tmp.3 = icmp ne i32 %tmp.2, 0\n"
        "  br i1 %tmp.3, label %if.then.3, label %if.else.5\n"
        "if.then.3:\n"
        "  %tmp.4 = load i32, ptr %var.1, align 4\n"
        "  %tmp.5 = icmp ne i32 %tmp.4, 0\n"
        "  br i1 %tmp.5, label %if.then.6, label %if.end.7\n"
        "if.then.6:\n"
        "  store i32 0, ptr %var.0, align 4\n"
        "  br label %if.end.7\n"
        "if.end.7:\n"
        "  br label %if.end.4\n"
        "if.else.5:\n"
        "  store i32 0, ptr %var.0, align 4\n"
        "  br label %if.end.4\n"
        "if.end.4:\n"
        "  br label %while.cond.0\n"
        "while.end.2:\n"
        "  ret i32 0\n"
        "}\n";
    if (controlIR != expectedControl) {
        std::cerr << "Nested branches should rejoin before the loop back edge\n";
        return 1;
    }

    minic::ASTNode runtimeProgram;
    addInitializedDeclaration(runtimeProgram, "a", makeNode(ASTNodeType::Number, "0"));
    auto read = makeNode(ASTNodeType::Read);
    read->children.push_back(makeNode(ASTNodeType::Identifier, "a"));
    runtimeProgram.children.push_back(std::move(read));

    auto write = makeNode(ASTNodeType::Write);
    write->children.push_back(makeNode(ASTNodeType::Identifier, "a"));
    auto conditionalWrite = makeNode(ASTNodeType::If);
    conditionalWrite->children.push_back(
        makeBinary("/", makeNode(ASTNodeType::Number, "9"), makeNode(ASTNodeType::Identifier, "a")));
    conditionalWrite->children.push_back(std::move(write));
    runtimeProgram.children.push_back(std::move(conditionalWrite));

    const std::filesystem::path runtimePath = "runtime_calls.ll";
    if (!generator.generate(runtimeProgram, runtimePath, diagnostics) || !diagnostics.empty()) {
        std::cerr << "Division and runtime calls should generate IR\n";
        return 1;
    }
    const std::string runtimeIR = readIR(runtimePath);
    const std::string expectedRuntime =
        "declare i32 @minic_read()\n"
        "declare void @minic_write(i32)\n"
        "declare void @minic_division_error() noreturn\n"
        "define i32 @main() {\n"
        "entry:\n"
        "  %var.0 = alloca i32, align 4\n"
        "  store i32 0, ptr %var.0, align 4\n"
        "  %tmp.0 = call i32 @minic_read()\n"
        "  store i32 %tmp.0, ptr %var.0, align 4\n"
        "  %tmp.1 = load i32, ptr %var.0, align 4\n"
        "  %tmp.2 = icmp eq i32 %tmp.1, 0\n"
        "  %tmp.3 = icmp eq i32 9, -2147483648\n"
        "  %tmp.4 = icmp eq i32 %tmp.1, -1\n"
        "  %tmp.5 = and i1 %tmp.3, %tmp.4\n"
        "  %tmp.6 = or i1 %tmp.2, %tmp.5\n"
        "  br i1 %tmp.6, label %div.error.0, label %div.valid.1\n"
        "div.error.0:\n"
        "  call void @minic_division_error()\n"
        "  unreachable\n"
        "div.valid.1:\n"
        "  %tmp.7 = sdiv i32 9, %tmp.1\n"
        "  %tmp.8 = icmp ne i32 %tmp.7, 0\n"
        "  br i1 %tmp.8, label %if.then.2, label %if.end.3\n"
        "if.then.2:\n"
        "  %tmp.9 = load i32, ptr %var.0, align 4\n"
        "  call void @minic_write(i32 %tmp.9)\n"
        "  br label %if.end.3\n"
        "if.end.3:\n"
        "  ret i32 0\n"
        "}\n";
    if (runtimeIR != expectedRuntime) {
        std::cerr << "Division guards and runtime calls should use the expected blocks and ABI\n";
        return 1;
    }

    diagnostics.clear();
    const minic::ASTNode emptyProgram;
    if (generator.generate(emptyProgram, ".", diagnostics) || diagnostics.size() != 1 ||
        diagnostics.front().stage != minic::CompileStage::IRGeneration ||
        diagnostics.front().severity != minic::Severity::Error) {
        std::cerr << "A directory used as an IR output file should produce an IR error\n";
        return 1;
    }

    return 0;
}
