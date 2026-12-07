#pragma once

#include <minic/Diagnostic.h>
#include <minic/Lexer.h>
#include <filesystem>
#include <memory>

namespace minic {

struct LexerGeneratorOptions {
    std::filesystem::path dumpDir;
};

class LexerGenerator {
public:
    std::unique_ptr<Lexer> generate(const std::filesystem::path& rulesFile,
                                    Diagnostics& diagnostics);
    std::unique_ptr<Lexer> generate(const std::filesystem::path& rulesFile,
                                    const LexerGeneratorOptions& options,
                                    Diagnostics& diagnostics);
};

} // namespace minic
