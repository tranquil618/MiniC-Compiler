#include <minic/ParserGenerator.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {

using namespace minic;

void require(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

const ASTNode& child(const ASTNode& node, std::size_t index)
{
    const auto& result = node.children.at(index);
    require(result != nullptr, "AST child is null");
    return *result;
}

std::string readFile(const std::filesystem::path& path)
{
    std::ifstream input(path);
    require(static_cast<bool>(input), "cannot open generated file");
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void checkExpression(const Parser& parser, const std::filesystem::path& output)
{
    Diagnostics diagnostics;
    auto root = parser.parse({
        {"KW_INT", "int", {}}, {"IDENT", "a", {}}, {"ASSIGN", "=", {}},
        {"NUMBER", "1", {}}, {"PLUS", "+", {1, 11, 10}}, {"NUMBER", "2", {}},
        {"STAR", "*", {}}, {"NUMBER", "3", {}}, {"SEMICOLON", ";", {}}, {"EOF", "", {}}
    }, diagnostics);
    require(root && diagnostics.empty(), "initialized declaration must parse");
    const auto& declaration = child(*root, 0);
    require(declaration.type == ASTNodeType::VarDecl && child(declaration, 0).value == "a",
            "expected declaration of a");
    const auto& plus = child(declaration, 1);
    require(plus.type == ASTNodeType::BinaryExpr && plus.value == "+" &&
                plus.location.column == 11 && child(plus, 0).value == "1",
            "expected addition at the expression root");
    const auto& multiply = child(plus, 1);
    require(multiply.type == ASTNodeType::BinaryExpr && multiply.value == "*" &&
                child(multiply, 0).value == "2" && child(multiply, 1).value == "3",
            "multiplication must bind more tightly than addition");

    const auto dot = output / "ast.dot";
    require(exportAST(*root, dot, diagnostics) && diagnostics.empty(), "AST export failed");
    const auto content = readFile(dot);
    require(content.find("digraph AST") == 0 && content.find("n0 -> n1;") != std::string::npos,
            "DOT output must link the program to its statement");
}

void checkDanglingElse(const Parser& parser)
{
    Diagnostics diagnostics;
    auto root = parser.parse({
        {"KW_IF", "if", {}}, {"LPAREN", "(", {}}, {"IDENT", "a", {}}, {"RPAREN", ")", {}},
        {"KW_IF", "if", {}}, {"LPAREN", "(", {}}, {"IDENT", "b", {}}, {"RPAREN", ")", {}},
        {"KW_WRITE", "write", {}}, {"LPAREN", "(", {}}, {"NUMBER", "1", {}}, {"RPAREN", ")", {}},
        {"SEMICOLON", ";", {}}, {"KW_ELSE", "else", {}},
        {"KW_WRITE", "write", {}}, {"LPAREN", "(", {}}, {"NUMBER", "2", {}}, {"RPAREN", ")", {}},
        {"SEMICOLON", ";", {}}, {"EOF", "", {}}
    }, diagnostics);
    require(root && diagnostics.empty(), "nested if must parse");
    const auto& outer = child(*root, 0);
    require(outer.type == ASTNodeType::If && outer.children.size() == 2, "outer if has only a then branch");
    const auto& inner = child(outer, 1);
    require(inner.type == ASTNodeType::If && inner.children.size() == 3 &&
                child(child(inner, 2), 0).value == "2",
            "else must bind to the inner if");
}

void checkTokenStream(const Parser& parser)
{
    Diagnostics diagnostics;
    const Token eof{"EOF", "", {1, 9, 8}};
    auto root = parser.parse({eof}, diagnostics);
    require(root && root->type == ASTNodeType::Program && root->children.empty() &&
                root->location.column == 9 && diagnostics.empty(),
            "empty input must produce an empty program at EOF");
    require(!parser.parse({{"KW_INT", "int", {}}, {"IDENT", "a", {}}, eof}, diagnostics),
            "declaration missing a semicolon must be rejected");
    require(diagnostics.size() == 1 && diagnostics.back().stage == CompileStage::Parser &&
                diagnostics.back().location && diagnostics.back().location->column == 9,
            "syntax error must identify the unexpected token");
    diagnostics.clear();
    require(!parser.parse({eof, {"NUMBER", "1", {1, 10, 9}}}, diagnostics),
            "tokens after EOF must be rejected");
    require(diagnostics.size() == 1 && diagnostics.back().location &&
                diagnostics.back().location->column == 10,
            "diagnostic must point to the first token after EOF");
}

void checkConflict(ParserGenerator& generator, const std::filesystem::path& output)
{
    const auto path = output / "ambiguous.rules";
    std::ofstream rules(path);
    rules << "%start S\nS -> S S\nS -> X\n";
    rules.close();
    require(static_cast<bool>(rules), "cannot write ambiguous grammar fixture");

    Diagnostics diagnostics;
    require(!generator.generate(path, diagnostics), "ambiguous grammar must fail table construction");
    require(diagnostics.size() == 1 && diagnostics.back().stage == CompileStage::ParserGenerator &&
                diagnostics.back().message.find("action conflict") != std::string::npos,
            "ambiguous grammar must report an ACTION conflict");
}

} // namespace

int main(int argc, char* argv[])
{
    try {
        require(argc == 3, "expected the grammar path and output directory");
        const std::filesystem::path output = argv[2];
        ParserGenerator generator;
        Diagnostics diagnostics;
        auto parser = generator.generate(argv[1], ParserGeneratorOptions{output}, diagnostics);
        require(parser && diagnostics.empty(), "MiniC parser generation failed");
        const auto items = readFile(output / "lr_items.txt");
        const auto table = readFile(output / "lr_table.txt");
        require(items.find("[@Start -> · Program, EOF]") != std::string::npos &&
                    table.find("ACTION EOF: Accept") != std::string::npos,
                "generated LR artifacts are missing their start or accept entry");
        checkExpression(*parser, output);
        checkDanglingElse(*parser);
        checkTokenStream(*parser);
        checkConflict(generator, output);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
