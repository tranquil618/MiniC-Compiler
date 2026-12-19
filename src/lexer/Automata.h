#pragma once

#include "RegexParser.h"
#include "RuleReader.h"

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace minic::lex{
    struct NfaEdge{
        int target =-1;
        CharacterSet characters;
        bool epsilon =false;
    };

    struct NfaState{
        std::vector<NfaEdge> edges;
        int acceptingRule =-1;
    };

    struct Nfa{
        std::vector<NfaState> states;
        int start =0;
    };

    struct DfaState{
        std::array<int,AlphabetSize> transitions;
        int acceptingRule=-1;

        DfaState(){transitions.fill(-1);}
    };

    struct Dfa{
        std::vector<DfaState> states;
        int start=0;
    };

    Nfa buildNfa(const std::vector<std::unique_ptr<RegexNode>>& patterns);
    Dfa determinize(const Nfa& nfa);
    Dfa minimize(const Dfa& dfa);

    bool exportDot(const Nfa& nfa,const std::vector<LexerRule>& rules,const std::filesystem::path& file,std::string& error);
    bool exportDot(const Dfa& dfa,const std::vector<LexerRule>& rules,const std::filesystem::path& file,std::string& error);
    
}