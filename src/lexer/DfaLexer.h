#pragma once

#include "Automata.h"
#include "RuleReader.h"
#include <minic/Lexer.h>
#include <string>
#include <vector>

namespace minic::lex {

    class DfaLexer final : public Lexer {
    public:
        DfaLexer(Dfa automaton, std::vector<LexerRule> rules);
        std::vector<Token> tokenize(const std::string& source,
                                Diagnostics& diagnostics) const override;
        std::vector<std::string> tokenTypes() const override;

    private:
        Dfa automaton_;
        std::vector<LexerRule> rules_;
    };
} 