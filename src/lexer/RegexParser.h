#pragma once

#include <bitset>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace minic::lex {
    constexpr std::size_t AlphabetSize =128;
    using CharacterSet =std::bitset<AlphabetSize>;

    enum class RegexKind{ Characters,Concatenate,Alternate,Star,Plus,Optional};

    struct RegexNode{
        RegexKind kind =RegexKind::Characters;
        CharacterSet characters;
        std::vector<std::unique_ptr<RegexNode>> children;
    };

    std::unique_ptr<RegexNode> parseRegex(const std::string& pattern,std::string& error);

    bool nullable(const RegexNode& node);
    
}