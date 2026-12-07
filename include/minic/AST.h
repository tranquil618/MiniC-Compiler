#pragma once

#include <minic/SourceLocation.h>
#include <memory>
#include <string>
#include <vector>

namespace minic {

enum class ASTNodeType {
    Program, Block, VarDecl, Assign, If, While,
    Read, Write, BinaryExpr, Identifier, Number
};
struct ASTNode {
    ASTNodeType type = ASTNodeType::Program;
    std::string value;
    SourceLocation location;
    std::vector<std::unique_ptr<ASTNode>> children;
};
using ASTPtr = std::unique_ptr<ASTNode>;

} // namespace minic
