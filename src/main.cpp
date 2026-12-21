#include <minic/LexerGenerator.h>
#include <minic/Backend.h>
#include <minic/SemanticAnalyzer.h>
#include <minic/IRGenerator.h>
#include <optional>
#include <minic/ParserGenerator.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <spawn.h>
#include <sys/wait.h>
extern char** environ;
#endif

namespace fs = std::filesystem;
using namespace minic;

namespace {
fs::path defaultRules(const fs::path& relative, const char* fallback) {
    if (fs::exists(relative)) return relative;
    if (fallback && *fallback) {
        const auto candidate = fs::u8path(fallback);
        if (fs::exists(candidate)) return candidate;
    }
    return relative;
}

struct Options {
    fs::path source, output = "output";
    fs::path lexer = defaultRules("grammar/lexer.rules",
#ifdef MINIC_DEFAULT_LEXER_RULES
        MINIC_DEFAULT_LEXER_RULES
#else
        nullptr
#endif
    );
    fs::path parser = defaultRules("grammar/parser.rules",
#ifdef MINIC_DEFAULT_PARSER_RULES
        MINIC_DEFAULT_PARSER_RULES
#else
        nullptr
#endif
    );
    bool dump = false;
    bool svg = false;
    std::optional<OptimizationLevel> level;
};

void usage() {
    std::cout << "Usage: minic source.mc [-o directory] [--lexer-rules file] [--parser-rules file]\n"
                 "             [--dump] [--svg] [-O0|-O1|-O2|-O3]\n"
                 "Mini-C writes output.ll. Add -O0 through -O3 to build a native program.\n"
                 "       minic input.ll [-O0|-O1|-O2|-O3] [-o directory] (default -O0)\n"
                 "--svg renders the AST and any dumped automata with Graphviz.\n"
                 "Run from project root. Outputs: tokens.txt and ast.dot.\n"
                 "--dump also writes nfa.dot, dfa.dot, min_dfa.dot, lr_items.txt and lr_table.txt.\n";
}

Options arguments(int argc, char** argv) {
    Options opts;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg.size() == 3 && arg.substr(0, 2) == "-O" && arg[2] >= '0' && arg[2] <= '3') {
            opts.level = static_cast<OptimizationLevel>(arg[2] - '0');
        } else if (arg == "--svg") {
            opts.svg = true;
        } else if (arg == "--dump") {
            opts.dump = true;
        } else if (arg == "-o" || arg == "--lexer-rules" || arg == "--parser-rules") {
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

// 直接把参数传给 dot，路径里有空格也能用
bool render(const fs::path& svg) {
    auto dot = svg;
    dot.replace_extension(".dot");
#ifdef _WIN32
    const auto input = L"\"" + dot.wstring() + L"\"";
    const auto output = L"\"" + svg.wstring() + L"\"";
    const wchar_t* args[] = {L"dot", L"-Tsvg", input.c_str(), L"-o", output.c_str(), nullptr};
    const auto exe = L"C:\\Program Files\\Graphviz\\bin\\dot.exe";
    return _wspawnvp(_P_WAIT, fs::exists(exe) ? exe : L"dot.exe", args) == 0;
#else
    std::string cmd = "dot", format = "-Tsvg", input = dot.string(), flag = "-o", output = svg.string();
    char* args[] = {cmd.data(), format.data(), input.data(), flag.data(), output.data(), nullptr};
    pid_t pid;
    if (posix_spawnp(&pid, cmd.c_str(), nullptr, nullptr, args, environ)) return false;
    int status;
    return waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

void prepare(const Options& opts, const std::vector<fs::path>& outputs) {
    // 把路径都检查一遍，以免输入文件和输出文件重名
    for (const auto& file : outputs) {
        if (fs::is_symlink(file)) throw std::runtime_error("Output is a symlink: " + file.u8string());
        if (!fs::exists(file)) continue;
        if (!fs::is_regular_file(file)) throw std::runtime_error("Invalid output: " + file.u8string());
        for (const auto& input : {opts.source, opts.lexer, opts.parser})
            if (fs::exists(input) && fs::equivalent(input, file))
                throw std::runtime_error("Input conflicts with output: " + file.u8string());
    }
    fs::create_directories(opts.output);
    // 只清理本次文件
    for (const auto& file : outputs) fs::remove(file);
}

struct BackendFiles {
    fs::path ir, assembly, object, program;
    std::vector<fs::path> paths() const { return {ir, assembly, object, program}; }
};

BackendFiles backendFiles(const Options& opts) {
    const auto ir = opts.output / "optimized.ll";
    const auto assembly = opts.output / "output.s";
#ifdef _WIN32
    const auto object = opts.output / "output.obj";
    const auto program = opts.output / "program.exe";
#else
    const auto object = opts.output / "output.o";
    const auto program = opts.output / "program";
#endif
    return {ir, assembly, object, program};
}

int compileIR(const Options& opts, const fs::path& input) {
    const auto [ir, assembly, object, program] = backendFiles(opts);
    Backend backend;
    Diagnostics d;
    // 汇编和目标文件都从同一份 IR 生成
    const bool ok = backend.optimize(input, ir, opts.level.value_or(OptimizationLevel::O0), d)
        && backend.generateAssembly(ir, assembly, d)
        && backend.generateObject(ir, object, d)
        && backend.link(object, program, d);
    if (!report(d, input, "backend") || !ok) return 1;
    for (const auto& path : {ir, assembly, object, program})
        std::cout << "Generated " << path.u8string() << '\n';
    return 0;
}

int compile(const Options& opts) {
    if (opts.source.extension() == ".ll") {
        if (opts.dump || opts.svg) throw std::invalid_argument("--dump and --svg require Mini-C input");
        prepare(opts, backendFiles(opts).paths());
        return compileIR(opts, opts.source);
    }
    const auto irFile = opts.output / "output.ll";
    const auto tokenFile = opts.output / "tokens.txt";
    const auto astFile = opts.output / "ast.dot";
    std::vector<fs::path> outputs{tokenFile, astFile};
    if (opts.dump) {
        for (const auto* name : {"nfa.dot", "dfa.dot", "min_dfa.dot", "lr_items.txt", "lr_table.txt"})
            outputs.push_back(opts.output / name);
    }
    if (opts.svg) {
        const auto count = outputs.size();
        for (std::size_t i = 0; i < count; ++i) {
            auto path = outputs[i];
            if (path.extension() == ".dot") outputs.push_back(path.replace_extension(".svg"));
        }
    }
    // 前端报错时也要清掉上次的可执行文件
    auto pending = opts.level ? backendFiles(opts).paths() : std::vector<fs::path>{};
    pending.push_back(irFile);
    pending.insert(pending.end(), outputs.begin(), outputs.end());
    prepare(opts, pending);

    std::ifstream input(opts.source, std::ios::binary);
    if (!input || !fs::is_regular_file(opts.source))
        throw std::runtime_error("Cannot read " + opts.source.u8string());
    const std::string source{std::istreambuf_iterator<char>(input), {}};

    Diagnostics diagnostics;
    // 目录留空就跳过中间文件的导出
    const auto dumpDir = opts.dump ? opts.output : fs::path{};
    auto lexer = LexerGenerator{}.generate(opts.lexer, LexerGeneratorOptions{dumpDir}, diagnostics);
    if (!report(diagnostics, opts.lexer, "lexer generator") || !lexer) return 1;
    auto tokens = lexer->tokenize(source, diagnostics);
    if (!report(diagnostics, opts.source, "lexer")) return 1;
    const bool saved = exportTokens(tokens, tokenFile, diagnostics);
    if (!report(diagnostics, tokenFile, "token export") || !saved) return 1;

    auto parser = ParserGenerator{}.generate(opts.parser, ParserGeneratorOptions{dumpDir}, diagnostics);
    if (!report(diagnostics, opts.parser, "parser generator") || !parser) return 1;
    // 核对语法终结符是否均已在词法规则中定义（允许词法多出 COMMA 等未使用符号）
    const auto definedTokens = lexer->tokenTypes();
    const std::unordered_set<std::string> tokenSet(definedTokens.begin(), definedTokens.end());
    for (const auto& terminal : parser->terminals()) {
        if (tokenSet.count(terminal) == 0) {
            diagnostics.push_back({
                CompileStage::ParserGenerator,
                Severity::Error,
                "Parser terminal '" + terminal + "' is not defined in lexer rules",
                std::nullopt
            });
        }
    }
    if (!report(diagnostics, opts.parser, "parser generator")) return 1;
    // tokens.txt 留下直观观测，把 Token 传给语法分析器
    auto ast = parser->parse(tokens, diagnostics);
    if (!report(diagnostics, opts.source, "parser") || !ast) return 1;
    const bool exported = exportAST(*ast, astFile, diagnostics);
    if (!report(diagnostics, astFile, "AST export") || !exported) return 1;
    for (const auto& file : outputs) {
        if (file.extension() == ".svg" && (!render(file) || !fs::exists(file) || !fs::file_size(file))) {
            fs::remove(file);
            throw std::runtime_error("Cannot render " + file.u8string() + ". Check Graphviz (dot).");
        }
        std::cout << "Generated " << file.u8string() << '\n';
    }
    const bool valid = SemanticAnalyzer{}.analyze(*ast, diagnostics);
    if (!report(diagnostics, opts.source, "semantic") || !valid) return 1;
    const bool generated = IRGenerator{}.generate(*ast, irFile, diagnostics);
    if (!report(diagnostics, opts.source, "IR generation") || !generated) return 1;
    std::cout << "Generated " << irFile.u8string() << '\n';
    return opts.level ? compileIR(opts, irFile) : 0;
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
