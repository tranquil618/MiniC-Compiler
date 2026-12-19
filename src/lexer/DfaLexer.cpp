#include "DfaLexer.h"

#include <algorithm>
#include <utility>

namespace minic::lex{
    DfaLexer::DfaLexer(Dfa automaton, std::vector<LexerRule> rules)
    : automaton_(std::move(automaton)), rules_(std::move(rules)) {}

    std::vector<std::string> DfaLexer::tokenTypes() const{
        std::vector<std::string> types;
        for(const auto& rule:rules_){
            if(!rule.skip()&& std::find(types.begin(),types.end(),rule.name)==types.end()){
                types.push_back(rule.name);
            }
        }
        return types;
    }

    std::vector<Token> DfaLexer::tokenize(const std::string& source,Diagnostics& diagnostics) const{
        std::vector<Token> tokens;
        SourceLocation location;
        std::size_t begin =0;
        while(begin<source.size()){
            //从当前位置尝试最长匹配。即使经过某个接受态，也继续向前看
            //直到没有转移，再回到最后的接受位置。例如 intx 应整体识别为 IDENT
            int state =automaton_.start;
            int bestRule =-1;
            std::size_t bestEnd=begin;
            for(std::size_t cursor =begin;cursor< source.size();++cursor){
                const auto c=static_cast<unsigned char>(source[cursor]);
                if(c>=AlphabetSize) break;
                state =automaton_.states[state].transitions[c];
                if(state<0) break;
                const int rule =automaton_.states[state].acceptingRule;
                if(rule>=0){
                    bestRule =rule;
                    bestEnd =cursor+1;
                }
            }
            if(bestRule<0){
                const auto byte =static_cast<unsigned char>(source[begin]);
                const auto detail =byte>=32 && byte<127 ? std::string("'") +source[begin]+"'":"byte "+std::to_string(byte);
                diagnostics.push_back({CompileStage::Lexer, Severity::Error,"unexpected source character " + detail, location});
                return{};
            }
            const auto& rule =rules_[bestRule];
            if(!rule.skip()){
                tokens.push_back({rule.name, source.substr(begin, bestEnd - begin), location});
            }
            //仅更新最后确认匹配的部分，试探过但未匹配的字符留给下一个 Token
            //跳过的空白也占源码位置。CRLF 占两个字节，只在 LF 处增加行号
            for(std::size_t cursor =begin ;cursor<bestEnd;++cursor){
                ++location.offset;
                if(source[cursor]=='\n'){
                    ++location.line;
                    location.column =1;
                }
                else{
                    ++location.column;
                }
            }
            begin=bestEnd;
        }
        tokens.push_back({"EOF","",location});
        return tokens;
    }
}