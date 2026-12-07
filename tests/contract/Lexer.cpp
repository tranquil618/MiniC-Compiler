#include <minic/Lexer.h>
#include <type_traits>

static_assert(std::is_abstract_v<minic::Lexer>);
static_assert(std::has_virtual_destructor_v<minic::Lexer>);
static_assert(std::is_same_v<
    decltype(&minic::exportTokens),
    bool (*)(const std::vector<minic::Token>&,
             const std::filesystem::path&,
             minic::Diagnostics&)>);
