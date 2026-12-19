#include <minic/LexerGenerator.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace minic;

void require(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::string readFile(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    require(static_cast<bool>(input), "cannot open generated file");
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void checkFixtureAndExport(const Lexer& lexer, const std::filesystem::path& output)
{
    Diagnostics diagnostics;
    const auto tokens = lexer.tokenize("int a = 10;", diagnostics);
    require(diagnostics.empty() && tokens.size() == 6,
            "fixture 'int a = 10;' must produce 6 tokens");
    require(tokens[0].type == "KW_INT" && tokens[0].lexeme == "int" &&
                tokens[0].location.line == 1 && tokens[0].location.column == 1 &&
                tokens[0].location.offset == 0,
            "unexpected token 0 in fixture");
    require(tokens[1].type == "IDENT" && tokens[1].lexeme == "a" &&
                tokens[1].location.line == 1 && tokens[1].location.column == 5 &&
                tokens[1].location.offset == 4,
            "unexpected token 1 in fixture");
    require(tokens[2].type == "ASSIGN" && tokens[2].lexeme == "=" &&
                tokens[2].location.line == 1 && tokens[2].location.column == 7 &&
                tokens[2].location.offset == 6,
            "unexpected token 2 in fixture");
    require(tokens[3].type == "NUMBER" && tokens[3].lexeme == "10" &&
                tokens[3].location.line == 1 && tokens[3].location.column == 9 &&
                tokens[3].location.offset == 8,
            "unexpected token 3 in fixture");
    require(tokens[4].type == "SEMICOLON" && tokens[4].lexeme == ";" &&
                tokens[4].location.line == 1 && tokens[4].location.column == 11 &&
                tokens[4].location.offset == 10,
            "unexpected token 4 in fixture");
    require(tokens[5].type == "EOF" && tokens[5].lexeme.empty() &&
                tokens[5].location.line == 1 && tokens[5].location.column == 12 &&
                tokens[5].location.offset == 11,
            "unexpected EOF token in fixture");

    const auto tokenFile = output / "tokens.txt";
    require(exportTokens(tokens, tokenFile, diagnostics) && diagnostics.empty(),
            "exportTokens must succeed on valid token stream");
    const std::string expected =
        "KW_INT\tint\t1\t1\t0\n"
        "IDENT\ta\t1\t5\t4\n"
        "ASSIGN\t=\t1\t7\t6\n"
        "NUMBER\t10\t1\t9\t8\n"
        "SEMICOLON\t;\t1\t11\t10\n"
        "EOF\t\t1\t12\t11\n";
    require(readFile(tokenFile) == expected, "exported tokens.txt does not match contract format");

    require(!exportTokens({}, output / "empty_tokens.txt", diagnostics),
            "exportTokens must reject an empty token stream");
    require(diagnostics.size() == 1 && diagnostics.back().stage == CompileStage::Lexer &&
                diagnostics.back().severity == Severity::Error,
            "exportTokens failure must append a Lexer error");
}

void checkLongestMatchAndLocations(const Lexer& lexer)
{
    Diagnostics diagnostics;
    const auto keywords = lexer.tokenize("int1 integer iff else_if while0 reader write_x _a0", diagnostics);
    require(diagnostics.empty() && keywords.size() == 9 && keywords.back().type == "EOF",
            "keyword prefixes must tokenize without errors");
    for (std::size_t i = 0; i < 8; ++i) {
        require(keywords[i].type == "IDENT", "keyword prefix must be recognized as IDENT");
    }

    const auto ops = lexer.tokenize("a==b!=c<=d>=e<f>g=h+i-j*k/l,m", diagnostics);
    const std::vector<std::string> expectedOps{
        "IDENT", "EQ", "IDENT", "NE", "IDENT", "LE", "IDENT", "GE",
        "IDENT", "LT", "IDENT", "GT", "IDENT", "ASSIGN", "IDENT", "PLUS",
        "IDENT", "MINUS", "IDENT", "STAR", "IDENT", "SLASH", "IDENT", "COMMA",
        "IDENT", "EOF"
    };
    require(diagnostics.empty() && ops.size() == expectedOps.size(),
            "adjacent operators must split via longest match");
    for (std::size_t i = 0; i < expectedOps.size(); ++i) {
        require(ops[i].type == expectedOps[i], "unexpected operator token sequence");
    }

    const auto empty = lexer.tokenize("", diagnostics);
    require(diagnostics.empty() && empty.size() == 1 && empty[0].type == "EOF" &&
                empty[0].location.line == 1 && empty[0].location.column == 1 &&
                empty[0].location.offset == 0,
            "empty source must return a single EOF at 1:1/0");

    const auto crlf = lexer.tokenize("int a;\r\n\twrite(a);\n", diagnostics);
    require(diagnostics.empty() && crlf.size() == 9 &&
                crlf[3].type == "KW_WRITE" &&
                crlf[3].location.line == 2 && crlf[3].location.column == 2 &&
                crlf[3].location.offset == 9 &&
                crlf.back().type == "EOF" &&
                crlf.back().location.line == 3 && crlf.back().location.column == 1 &&
                crlf.back().location.offset == 19,
            "CRLF and tab location tracking mismatch");
}

void checkDiagnosticsAndErrors(const Lexer& lexer)
{
    Diagnostics diagnostics;
    diagnostics.push_back({CompileStage::Backend, Severity::Warning, "sentinel", std::nullopt});

    const auto badAscii = lexer.tokenize("int a = @;", diagnostics);
    require(badAscii.empty() && diagnostics.size() == 2 &&
                diagnostics[0].message == "sentinel" &&
                diagnostics[1].stage == CompileStage::Lexer &&
                diagnostics[1].severity == Severity::Error &&
                diagnostics[1].location &&
                diagnostics[1].location->line == 1 &&
                diagnostics[1].location->column == 9 &&
                diagnostics[1].location->offset == 8,
            "illegal character '@' must fail at 1:9/8 without clearing existing diagnostics");

    diagnostics.clear();
    const auto badByte = lexer.tokenize(std::string("int \xE4 = 1;"), diagnostics);
    require(badByte.empty() && diagnostics.size() == 1 &&
                diagnostics[0].stage == CompileStage::Lexer &&
                diagnostics[0].location && diagnostics[0].location->column == 5 &&
                diagnostics[0].message.find("byte 228") != std::string::npos,
            "non-ASCII byte must fail cleanly with formatted byte diagnostic");
}

void checkGenericAndInvalidRules(LexerGenerator& generator, const std::filesystem::path& output)
{
    const auto customPath = output / "custom.rules";
    {
        std::ofstream out(customPath);
        out << "FLOAT  [0-9]+\\.[0-9]+\n"
            << "BOOL   true|false\n"
            << "OPT    ab?c\n"
            << "%skip  [ \\t\\r\\n]+\n";
        require(static_cast<bool>(out), "cannot write custom rules fixture");
    }

    Diagnostics diagnostics;
    auto customLexer = generator.generate(customPath, diagnostics);
    require(customLexer && diagnostics.empty(), "custom lexer rules must generate cleanly");
    const auto customTokens = customLexer->tokenize("3.14 true ac abc false", diagnostics);
    require(diagnostics.empty() && customTokens.size() == 6 &&
                customTokens[0].type == "FLOAT" && customTokens[0].lexeme == "3.14" &&
                customTokens[1].type == "BOOL" && customTokens[1].lexeme == "true" &&
                customTokens[2].type == "OPT" && customTokens[2].lexeme == "ac" &&
                customTokens[3].type == "OPT" && customTokens[3].lexeme == "abc" &&
                customTokens[4].type == "BOOL" && customTokens[4].lexeme == "false" &&
                customTokens[5].type == "EOF",
            "custom lexer failed to tokenize expected sequence");

    const auto nullablePath = output / "nullable.rules";
    {
        std::ofstream out(nullablePath);
        out << "BAD a*\n";
    }
    diagnostics.clear();
    require(!generator.generate(nullablePath, diagnostics) && diagnostics.size() == 1 &&
                diagnostics[0].stage == CompileStage::LexerGenerator,
            "nullable rule must be rejected");

    const auto eofPath = output / "reserved_eof.rules";
    {
        std::ofstream out(eofPath);
        out << "EOF end\n";
    }
    diagnostics.clear();
    require(!generator.generate(eofPath, diagnostics) && diagnostics.size() == 1 &&
                diagnostics[0].stage == CompileStage::LexerGenerator,
            "reserved rule name EOF must be rejected");

    const auto badRegexPath = output / "bad_regex.rules";
    {
        std::ofstream out(badRegexPath);
        out << "BROKEN (abc\n";
    }
    diagnostics.clear();
    require(!generator.generate(badRegexPath, diagnostics) && diagnostics.size() == 1 &&
                diagnostics[0].message.find("regex column ") != std::string::npos,
            "malformed regex must report formatted column diagnostic");
}

} // namespace

int main(int argc, char* argv[])
{
    try {
        require(argc == 3, "expected the lexer rules path and output directory");
        const std::filesystem::path output = argv[2];
        LexerGenerator generator;
        Diagnostics diagnostics;
        auto lexer = generator.generate(argv[1], LexerGeneratorOptions{output}, diagnostics);
        require(lexer && diagnostics.empty(), "MiniC lexer generation failed");
        require(lexer->tokenTypes().size() == 25, "MiniC lexer must expose 25 token types");

        const auto nfaDot = readFile(output / "nfa.dot");
        const auto dfaDot = readFile(output / "dfa.dot");
        const auto minDfaDot = readFile(output / "min_dfa.dot");
        require(nfaDot.find("digraph Automaton") == 0 &&
                    dfaDot.find("digraph Automaton") == 0 &&
                    minDfaDot.find("digraph Automaton") == 0,
                "automaton DOT files must be valid digraph outputs");
        require(minDfaDot.find("0-9") != std::string::npos &&
                    minDfaDot.find("A-Z") != std::string::npos,
                "DOT edge labels must compress contiguous ASCII ranges");

        checkFixtureAndExport(*lexer, output);
        checkLongestMatchAndLocations(*lexer);
        checkDiagnosticsAndErrors(*lexer);
        checkGenericAndInvalidRules(generator, output);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
