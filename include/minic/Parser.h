#pragma once

#include <minic/AST.h>
#include <minic/Diagnostic.h>
#include <minic/Token.h>
#include <filesystem>
#include <string>
#include <vector>

namespace minic {

class Parser {
public:
    virtual ~Parser() = default;

    virtual ASTPtr parse(const std::vector<Token>& tokens,
                         Diagnostics& diagnostics) const = 0;

    virtual std::vector<std::string> terminals() const = 0;
};

bool exportAST(const ASTNode& root,
               const std::filesystem::path& outputFile,
               Diagnostics& diagnostics);

} // namespace minic
