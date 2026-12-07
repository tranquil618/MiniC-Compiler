#include <minic/ParserGenerator.h>
#include <type_traits>

static_assert(std::is_default_constructible_v<minic::ParserGeneratorOptions>);
static_assert(std::is_same_v<
    decltype(static_cast<std::unique_ptr<minic::Parser> (minic::ParserGenerator::*)(
        const std::filesystem::path&, minic::Diagnostics&)>(
        &minic::ParserGenerator::generate)),
    std::unique_ptr<minic::Parser> (minic::ParserGenerator::*)(
        const std::filesystem::path&, minic::Diagnostics&)>);
static_assert(std::is_same_v<
    decltype(static_cast<std::unique_ptr<minic::Parser> (minic::ParserGenerator::*)(
        const std::filesystem::path&, const minic::ParserGeneratorOptions&, minic::Diagnostics&)>(
        &minic::ParserGenerator::generate)),
    std::unique_ptr<minic::Parser> (minic::ParserGenerator::*)(
        const std::filesystem::path&, const minic::ParserGeneratorOptions&, minic::Diagnostics&)>);
