#include <minic/IRGenerator.h>
#include <minic/LexerGenerator.h>
#include <minic/ParserGenerator.h>
#include <minic/SemanticAnalyzer.h>

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {

int fail(const char* message, const minic::Diagnostics& diagnostics) {
    std::cerr << message << '\n';
    for (const auto& diagnostic : diagnostics) {
        if (diagnostic.location) {
            std::cerr << diagnostic.location->line << ':' << diagnostic.location->column << ": ";
        }
        std::cerr << diagnostic.message << '\n';
    }
    return 1;
}

minic::ASTPtr parseSource(const std::string& source, const minic::Lexer& lexer,
                          const minic::Parser& parser, minic::Diagnostics& diagnostics) {
    const auto tokens = lexer.tokenize(source, diagnostics);
    if (tokens.empty()) {
        return nullptr;
    }
    return parser.parse(tokens, diagnostics);
}

} // namespace

int main(int argc, char* argv[]) {
    minic::Diagnostics diagnostics;
    if (argc != 4) {
        return fail("Expected lexer rules, parser rules and a Mini-C sample", diagnostics);
    }

    minic::LexerGenerator lexerGenerator;
    auto lexer = lexerGenerator.generate(argv[1], diagnostics);
    if (!lexer) {
        return fail("Could not create lexer", diagnostics);
    }
    minic::ParserGenerator parserGenerator;
    auto parser = parserGenerator.generate(argv[2], diagnostics);
    if (!parser) {
        return fail("Could not create parser", diagnostics);
    }

    std::ifstream input(argv[3], std::ios::binary);
    if (!input) {
        return fail("Could not open Mini-C sample", diagnostics);
    }
    const std::string source{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    auto root = parseSource(source, *lexer, *parser, diagnostics);
    if (!root) {
        return fail("Could not parse Mini-C sample", diagnostics);
    }

    // 通过公共接口接收真实 AST，语义检查成功后才进入 IR 生成。
    minic::SemanticAnalyzer analyzer;
    if (!analyzer.analyze(*root, diagnostics)) {
        return fail("The Mini-C sample should pass semantic analysis", diagnostics);
    }
    minic::IRGenerator generator;
    if (!generator.generate(*root, "sum_even.ll", diagnostics)) {
        return fail("The Mini-C sample should produce sum_even.ll", diagnostics);
    }

    // mini-C 没有一元负号，用减法构造 INT32_MIN 和 -1，触发运行时除法溢出。
    diagnostics.clear();
    auto overflowRoot = parseSource("write((0 - 2147483647 - 1) / (0 - 1));",
                                    *lexer, *parser, diagnostics);
    if (!overflowRoot || !analyzer.analyze(*overflowRoot, diagnostics) ||
        !generator.generate(*overflowRoot, "division_overflow.ll", diagnostics)) {
        return fail("The division overflow example should compile for a runtime check", diagnostics);
    }

    diagnostics.clear();
    auto invalidRoot = parseSource("write(missing);", *lexer, *parser, diagnostics);
    if (!invalidRoot || !diagnostics.empty()) {
        return fail("The undeclared-name example should parse successfully", diagnostics);
    }
    if (analyzer.analyze(*invalidRoot, diagnostics) || diagnostics.size() != 1 ||
        diagnostics.front().stage != minic::CompileStage::Semantic ||
        diagnostics.front().severity != minic::Severity::Error ||
        !diagnostics.front().location || diagnostics.front().location->column != 7) {
        return fail("Semantic analysis should reject the undeclared name at column 7", diagnostics);
    }

    return 0;
}
