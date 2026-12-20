#include <minic/LexerGenerator.h>
#include <minic/ParserGenerator.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
using namespace minic;

namespace {
struct Options {
    fs::path source, output = "output";
    fs::path lexer = "grammar/lexer.rules", parser = "grammar/parser.rules";
};

void usage() {
    std::cout << "Usage: minic source.mc [-o directory] [--lexer-rules file] [--parser-rules file]\n"
                 "Run from project root. Outputs: tokens.txt and ast.dot.\n";
}

Options arguments(int argc, char** argv) {
    Options opts;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-o" || arg == "--lexer-rules" || arg == "--parser-rules") {
            if (++i == argc || !*argv[i]) throw std::invalid_argument("Missing value for " + arg);
            if (arg == "-o") opts.output = argv[i];
            else if (arg == "--lexer-rules") opts.lexer = argv[i];
            else opts.parser = argv[i];
        } else if (arg.empty() || arg[0] == '-' || !opts.source.empty()) {
            throw std::invalid_argument("Unexpected argument: " + arg);
        } else opts.source = arg;
    }
    if (opts.source.empty()) throw std::invalid_argument("Missing source file");
    return opts;
}

bool report(Diagnostics& diagnostics, const fs::path& file, const char* stage) {
    bool ok = true;
    for (const auto& d : diagnostics) {
        std::cerr << file.u8string();
        if (d.location) std::cerr << ':' << d.location->line << ':' << d.location->column;
        const bool error = d.severity == Severity::Error;
        std::cerr << " [" << stage << "] " << (error ? "error: " : "warning: ") << d.message << '\n';
        if (error) ok = false;
    }
    diagnostics.clear();
    return ok;
}

int compile(const Options& opts) {
    const auto tokenFile = opts.output / "tokens.txt";
    const auto astFile = opts.output / "ast.dot";
    // Reserve only our two outputs. Never overwrite an input or follow an output symlink.
    for (const auto& file : {tokenFile, astFile}) {
        if (fs::is_symlink(file)) throw std::runtime_error("Output is a symlink: " + file.u8string());
        if (!fs::exists(file)) continue;
        if (!fs::is_regular_file(file)) throw std::runtime_error("Invalid output: " + file.u8string());
        for (const auto& input : {opts.source, opts.lexer, opts.parser})
            if (fs::exists(input) && fs::equivalent(input, file))
                throw std::runtime_error("Input conflicts with output: " + file.u8string());
    }
    fs::create_directories(opts.output);
    fs::remove(tokenFile);
    fs::remove(astFile);

    std::ifstream input(opts.source, std::ios::binary);
    if (!input || !fs::is_regular_file(opts.source))
        throw std::runtime_error("Cannot read " + opts.source.u8string());
    const std::string source{std::istreambuf_iterator<char>(input), {}};

    Diagnostics diagnostics;
    auto lexer = LexerGenerator{}.generate(opts.lexer, diagnostics);
    if (!report(diagnostics, opts.lexer, "lexer generator") || !lexer) return 1;
    auto tokens = lexer->tokenize(source, diagnostics);
    if (!report(diagnostics, opts.source, "lexer")) return 1;
    const bool saved = exportTokens(tokens, tokenFile, diagnostics);
    if (!report(diagnostics, tokenFile, "token export") || !saved) return 1;

    // Preserve the lexer's EOF and source locations. The text dump is for inspection only.
    auto parser = ParserGenerator{}.generate(opts.parser, diagnostics);
    if (!report(diagnostics, opts.parser, "parser generator") || !parser) return 1;
    auto ast = parser->parse(tokens, diagnostics);
    if (!report(diagnostics, opts.source, "parser") || !ast) return 1;
    const bool exported = exportAST(*ast, astFile, diagnostics);
    if (!report(diagnostics, astFile, "AST export") || !exported) return 1;
    std::cout << "Generated " << tokenFile.u8string() << " and " << astFile.u8string() << '\n';
    return 0;
}
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--help") {
        usage();
        return 0;
    }
    try {
        return compile(arguments(argc, argv));
    } catch (const std::exception& e) {
        std::cerr << "minic: " << e.what() << '\n';
        return 1;
    }
}
