#pragma once

#include <minic/AST.h>
#include <minic/Diagnostic.h>

namespace minic {

class SemanticAnalyzer {
public:
    bool analyze(const ASTNode& root, Diagnostics& diagnostics);
};

} // namespace minic
