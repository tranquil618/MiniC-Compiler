#pragma once

#include <minic/SourceLocation.h>
#include <optional>
#include <string>
#include <vector>

namespace minic {

enum class CompileStage {
    LexerGenerator, Lexer, ParserGenerator, Parser,
    Semantic, IRGeneration, Backend
};
enum class Severity { Warning, Error };
struct Diagnostic {
    CompileStage stage;
    Severity severity;
    std::string message;
    std::optional<SourceLocation> location;
};
using Diagnostics = std::vector<Diagnostic>;

} // namespace minic
