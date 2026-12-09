#pragma once

#include <string>
#include <vector>
#include <minic/Diagnostic.h>
#include <cstddef>
#include <filesystem>

namespace minic::lex{

    struct LexerRule{
        std::string name;
        std::string pattern;
        std::size_t line=0;

        bool skip() const { return name=="%skip";}
    };

    bool readRules(const std::filesystem::path& file,
               std::vector<LexerRule>& rules,
               Diagnostics& diagnostics);
}
