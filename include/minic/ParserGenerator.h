#pragma once

#include <minic/Diagnostic.h>
#include <minic/Parser.h>
#include <filesystem>
#include <memory>

namespace minic {

class ParserGenerator {
public:
    std::unique_ptr<Parser> generate(const std::filesystem::path& rulesFile,
                                     Diagnostics& diagnostics);
};

} // namespace minic
