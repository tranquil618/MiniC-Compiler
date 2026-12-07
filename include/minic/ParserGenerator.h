#pragma once

#include <minic/Diagnostic.h>
#include <minic/Parser.h>
#include <filesystem>
#include <memory>

namespace minic {

struct ParserGeneratorOptions {
    std::filesystem::path dumpDir;
};

class ParserGenerator {
public:
    std::unique_ptr<Parser> generate(const std::filesystem::path& rulesFile,
                                     Diagnostics& diagnostics);
    std::unique_ptr<Parser> generate(const std::filesystem::path& rulesFile,
                                     const ParserGeneratorOptions& options,
                                     Diagnostics& diagnostics);
};

} // namespace minic
