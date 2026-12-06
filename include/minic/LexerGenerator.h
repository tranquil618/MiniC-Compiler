#pragma once

#include <minic/Diagnostic.h>
#include <minic/Lexer.h>
#include <filesystem>
#include <memory>

namespace minic {

class LexerGenerator {
public:
    std::unique_ptr<Lexer> generate(const std::filesystem::path& rulesFile,
                                    Diagnostics& diagnostics);
};

} // namespace minic
