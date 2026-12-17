#include <minic/LexerGenerator.h>

#include "Automata.h"
#include "DfaLexer.h"
#include "RegexParser.h"
#include "RuleReader.h"

#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>
namespace minic{
    namespace{
        void generatorError(Diagnostics& diagnostics, const std::string& message) {
            diagnostics.push_back({CompileStage::LexerGenerator, Severity::Error,message, std::nullopt});
        }
    }
    std::unique_ptr<Lexer> LexerGenerator::generate(const std::filesystem::path& rulesFile,Diagnostics& diagnostics) {
        return generate(rulesFile, LexerGeneratorOptions{}, diagnostics);
    }

    std::unique_ptr<Lexer> LexerGenerator::generate(const std::filesystem::path& rulesFile,
                                               const LexerGeneratorOptions& options,
                                               Diagnostics& diagnostics) {
    std::vector<lex::LexerRule> rules;
    if (!lex::readRules(rulesFile, rules, diagnostics)) return nullptr;

    // 每棵正则树与原规则使用同一个下标，构造自动机时用这个下标决定优先级
    std::vector<std::unique_ptr<lex::RegexNode>> patterns;
        patterns.reserve(rules.size());
        for (const auto& rule : rules) {
            std::string error;
            auto pattern = lex::parseRegex(rule.pattern, error);
            const std::string prefix = rulesFile.u8string() + ":" +std::to_string(rule.line) + ": " + rule.name + ": ";
            if (!pattern) {
                generatorError(diagnostics, prefix + error);
                return nullptr;
            }
            // 即使是 %skip 也必须至少消耗一个字符，否则扫描位置可能永远不变。
            if (lex::nullable(*pattern)) {
                generatorError(diagnostics, prefix + "a lexer rule must not match the empty string");
                return nullptr;
            }
            patterns.push_back(std::move(pattern));
        }

        // Thompson 构造合并所有规则，再用子集构造确定化，最后合并等价状态
        const auto nfa = lex::buildNfa(patterns);
        const auto dfa = lex::determinize(nfa);
        auto minimized = lex::minimize(dfa);

        if (!options.dumpDir.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(options.dumpDir, ec);
            if (ec) {
                generatorError(diagnostics, "cannot create automaton dump directory " +options.dumpDir.u8string() + ": " + ec.message());
                return nullptr;
            }
            std::string error;
            if (!lex::exportDot(nfa, rules, options.dumpDir / "nfa.dot", error) ||
                !lex::exportDot(dfa, rules, options.dumpDir / "dfa.dot", error) ||
                !lex::exportDot(minimized, rules, options.dumpDir / "min_dfa.dot", error)) {
                generatorError(diagnostics, error);
                return nullptr;
            }
        }
        // 生成器退出后，扫描器独立持有转移表和规则，可反复扫描不同的源码
        return std::make_unique<lex::DfaLexer>(std::move(minimized), std::move(rules));
    }

}