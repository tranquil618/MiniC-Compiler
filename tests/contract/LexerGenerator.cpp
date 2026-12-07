#include <minic/LexerGenerator.h>
#include <type_traits>

static_assert(std::is_default_constructible_v<minic::LexerGeneratorOptions>);
static_assert(std::is_same_v<
    decltype(static_cast<std::unique_ptr<minic::Lexer> (minic::LexerGenerator::*)(
        const std::filesystem::path&, minic::Diagnostics&)>(
        &minic::LexerGenerator::generate)),
    std::unique_ptr<minic::Lexer> (minic::LexerGenerator::*)(
        const std::filesystem::path&, minic::Diagnostics&)>);
static_assert(std::is_same_v<
    decltype(static_cast<std::unique_ptr<minic::Lexer> (minic::LexerGenerator::*)(
        const std::filesystem::path&, const minic::LexerGeneratorOptions&, minic::Diagnostics&)>(
        &minic::LexerGenerator::generate)),
    std::unique_ptr<minic::Lexer> (minic::LexerGenerator::*)(
        const std::filesystem::path&, const minic::LexerGeneratorOptions&, minic::Diagnostics&)>);
