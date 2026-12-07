#pragma once

#include <minic/Diagnostic.h>
#include <minic/Token.h>
#include <filesystem>
#include <string>
#include <vector>

namespace minic {

class Lexer {
public:
    virtual ~Lexer() = default;

    virtual std::vector<Token> tokenize(const std::string& source,
                                        Diagnostics& diagnostics) const = 0;

    virtual std::vector<std::string> tokenTypes() const = 0;
};

bool exportTokens(const std::vector<Token>& tokens,
                  const std::filesystem::path& outputFile,
                  Diagnostics& diagnostics);

} // namespace minic
