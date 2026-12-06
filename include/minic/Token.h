#pragma once

#include <minic/SourceLocation.h>
#include <string>

namespace minic {

struct Token {
    std::string type;
    std::string lexeme;
    SourceLocation location;
};

} // namespace minic
