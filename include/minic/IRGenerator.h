#pragma once

#include <minic/AST.h>
#include <minic/Diagnostic.h>
#include <filesystem>

namespace minic {

class IRGenerator {
public:
    bool generate(const ASTNode& root,
                  const std::filesystem::path& outputFile,
                  Diagnostics& diagnostics);
};

} // namespace minic
