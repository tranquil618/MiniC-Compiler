#include <minic/SemanticAnalyzer.h>

#include <initializer_list>
#include <iostream>
#include <memory>
#include <string>
#include <utility>

namespace {

void addDeclaration(minic::ASTNode& scope, minic::SourceLocation location,
                    std::unique_ptr<minic::ASTNode> initializer = nullptr) {
    auto identifier = std::make_unique<minic::ASTNode>();
    identifier->type = minic::ASTNodeType::Identifier;
    identifier->value = "a";
    identifier->location = {location.line, location.column + 4, location.offset + 4};

    auto declaration = std::make_unique<minic::ASTNode>();
    declaration->type = minic::ASTNodeType::VarDecl;
    declaration->value = "int";
    declaration->location = location;
    declaration->children.push_back(std::move(identifier));
    if (initializer) {
        declaration->children.push_back(std::move(initializer));
    }
    scope.children.push_back(std::move(declaration));
}

std::unique_ptr<minic::ASTNode> makeLeaf(
    minic::ASTNodeType type, std::string value, minic::SourceLocation location) {
    auto node = std::make_unique<minic::ASTNode>();
    node->type = type;
    node->value = std::move(value);
    node->location = location;
    return node;
}

minic::ASTPtr makeStatement(minic::ASTNodeType type, minic::ASTPtr firstChild,
                            minic::ASTPtr secondChild = nullptr) {
    auto statement = std::make_unique<minic::ASTNode>();
    statement->type = type;
    statement->children.push_back(std::move(firstChild));
    if (secondChild) {
        statement->children.push_back(std::move(secondChild));
    }
    return statement;
}

} // namespace

int main() {
    minic::ASTNode program;
    program.type = minic::ASTNodeType::Program;
    minic::Diagnostics diagnostics;
    minic::SemanticAnalyzer analyzer;
    int failures = 0;

    if (!analyzer.analyze(program, diagnostics) || !diagnostics.empty()) {
        std::cerr << "An empty program should pass semantic analysis without diagnostics\n";
        ++failures;
    }

    diagnostics.clear();
    addDeclaration(program, {1, 1, 0});
    if (!analyzer.analyze(program, diagnostics) || !diagnostics.empty()) {
        std::cerr << "A single declaration should pass semantic analysis\n";
        ++failures;
    }

    diagnostics.clear();
    addDeclaration(program, {2, 1, 7});
    if (analyzer.analyze(program, diagnostics) || diagnostics.size() != 1 ||
        diagnostics.front().stage != minic::CompileStage::Semantic ||
        diagnostics.front().severity != minic::Severity::Error ||
        !diagnostics.front().location || diagnostics.front().location->line != 2 ||
        diagnostics.front().location->column != 5) {
        std::cerr << "The second declaration of a should produce one semantic error on line 2\n";
        ++failures;
    }

    diagnostics.clear();
    minic::ASTNode shadowingProgram;
    addDeclaration(shadowingProgram, {1, 1, 0});
    auto block = std::make_unique<minic::ASTNode>();
    block->type = minic::ASTNodeType::Block;
    addDeclaration(*block, {2, 3, 9}, makeLeaf(minic::ASTNodeType::Identifier, "a", {2, 11, 17}));
    shadowingProgram.children.push_back(std::move(block));
    if (!analyzer.analyze(shadowingProgram, diagnostics) || !diagnostics.empty()) {
        std::cerr << "An inner initializer may refer to the outer variable it shadows\n";
        ++failures;
    }

    diagnostics.clear();
    minic::ASTNode selfReference;
    addDeclaration(selfReference, {1, 1, 0},
                   makeLeaf(minic::ASTNodeType::Identifier, "a", {1, 9, 8}));
    if (analyzer.analyze(selfReference, diagnostics) || diagnostics.size() != 1 ||
        !diagnostics.front().location || diagnostics.front().location->column != 9) {
        std::cerr << "A declaration must not bind its own initializer\n";
        ++failures;
    }

    diagnostics.clear();
    minic::ASTNode numberProgram;
    addDeclaration(numberProgram, {1, 1, 0},
                   makeLeaf(minic::ASTNodeType::Number, "2147483647", {1, 9, 8}));
    if (!analyzer.analyze(numberProgram, diagnostics) || !diagnostics.empty()) {
        std::cerr << "INT32_MAX should be an accepted integer literal\n";
        ++failures;
    }

    diagnostics.clear();
    numberProgram.children.front()->children[1]->value = "2147483648";
    if (analyzer.analyze(numberProgram, diagnostics) || diagnostics.size() != 1 ||
        !diagnostics.front().location || diagnostics.front().location->column != 9) {
        std::cerr << "A literal above INT32_MAX should be rejected at its location\n";
        ++failures;
    }

    using minic::ASTNodeType;
    diagnostics.clear();
    minic::ASTNode straightLine;
    addDeclaration(straightLine, {1, 1, 0});
    straightLine.children.push_back(makeStatement(
        ASTNodeType::Read, makeLeaf(ASTNodeType::Identifier, "a", {2, 6, 12})));
    auto sum = makeLeaf(ASTNodeType::BinaryExpr, "+", {3, 7, 22});
    sum->children.push_back(makeLeaf(ASTNodeType::Identifier, "a", {3, 5, 20}));
    sum->children.push_back(makeLeaf(ASTNodeType::Number, "1", {3, 9, 24}));
    straightLine.children.push_back(makeStatement(
        ASTNodeType::Assign, makeLeaf(ASTNodeType::Identifier, "a", {3, 1, 16}), std::move(sum)));
    straightLine.children.push_back(makeStatement(
        ASTNodeType::Write, makeLeaf(ASTNodeType::Identifier, "a", {4, 7, 33})));
    if (!analyzer.analyze(straightLine, diagnostics) || !diagnostics.empty()) {
        std::cerr << "Read, assignment and write should accept a declared variable\n";
        ++failures;
    }

    for (const auto type : {ASTNodeType::Assign, ASTNodeType::Read, ASTNodeType::Write}) {
        diagnostics.clear();
        minic::ASTNode undeclared;
        auto name = makeLeaf(ASTNodeType::Identifier, "missing", {1, 3, 2});
        auto rightHandSide = type == ASTNodeType::Assign
            ? makeLeaf(ASTNodeType::Number, "1", {1, 13, 12})
            : nullptr;
        undeclared.children.push_back(makeStatement(type, std::move(name), std::move(rightHandSide)));
        if (analyzer.analyze(undeclared, diagnostics) || diagnostics.size() != 1 ||
            diagnostics.front().stage != minic::CompileStage::Semantic ||
            diagnostics.front().severity != minic::Severity::Error ||
            !diagnostics.front().location || diagnostics.front().location->column != 3) {
            std::cerr << "An undeclared variable should produce a semantic error at its name\n";
            ++failures;
        }
    }

    diagnostics.clear();
    minic::ASTNode nestedControl;
    addDeclaration(nestedControl, {1, 1, 0});
    auto loopBody = std::make_unique<minic::ASTNode>();
    loopBody->type = ASTNodeType::Block;
    auto branch = makeStatement(ASTNodeType::If,
                                makeLeaf(ASTNodeType::Identifier, "a", {3, 5, 20}));
    addDeclaration(*branch, {3, 8, 23});
    addDeclaration(*branch, {3, 20, 35});
    loopBody->children.push_back(std::move(branch));
    nestedControl.children.push_back(makeStatement(
        ASTNodeType::While, makeLeaf(ASTNodeType::Identifier, "a", {2, 8, 14}), std::move(loopBody)));
    if (!analyzer.analyze(nestedControl, diagnostics) || !diagnostics.empty()) {
        std::cerr << "Nested control flow should allow independent declarations in then and else\n";
        ++failures;
    }

    for (const auto type : {ASTNodeType::If, ASTNodeType::While}) {
        diagnostics.clear();
        minic::ASTNode control;
        auto statement = makeStatement(type, makeLeaf(ASTNodeType::Identifier, "missing", {1, 8, 7}));
        addDeclaration(*statement, {1, 17, 16});
        control.children.push_back(std::move(statement));
        if (analyzer.analyze(control, diagnostics) || diagnostics.size() != 1 ||
            !diagnostics.front().location || diagnostics.front().location->column != 8) {
            std::cerr << "The condition should reject an undeclared name\n";
            ++failures;
        }

        diagnostics.clear();
        control.children.front()->children[0] = makeLeaf(ASTNodeType::Number, "1", {1, 8, 7});
        control.children.push_back(makeStatement(
            ASTNodeType::Write, makeLeaf(ASTNodeType::Identifier, "a", {2, 7, 29})));
        if (analyzer.analyze(control, diagnostics) || diagnostics.size() != 1 ||
            !diagnostics.front().location || diagnostics.front().location->line != 2) {
            std::cerr << "A variable declared as a single controlled statement must stay local\n";
            ++failures;
        }
    }

    return failures == 0 ? 0 : 1;
}
