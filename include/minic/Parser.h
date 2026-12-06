#pragma once

#include <minic/AST.h>
#include <minic/Diagnostic.h>
#include <minic/Token.h>
#include <filesystem>
#include <vector>

namespace minic {

class Parser {
public:
    ASTPtr parse(const std::vector<Token>& tokens,
                 Diagnostics& diagnostics) const;
    bool exportAST(const ASTNode& root,
                   const std::filesystem::path& outputFile,
                   Diagnostics& diagnostics) const;
};

} // namespace minic
