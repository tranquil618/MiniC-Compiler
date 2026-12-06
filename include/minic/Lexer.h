#pragma once

#include <minic/Diagnostic.h>
#include <minic/Token.h>
#include <string>
#include <vector>

namespace minic {

class Lexer {
public:
    std::vector<Token> tokenize(const std::string& source,
                                Diagnostics& diagnostics) const;
};

} // namespace minic
