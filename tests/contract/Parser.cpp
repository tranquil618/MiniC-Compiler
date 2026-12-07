#include <minic/Parser.h>
#include <type_traits>

static_assert(std::is_abstract_v<minic::Parser>);
static_assert(std::has_virtual_destructor_v<minic::Parser>);
static_assert(std::is_same_v<
    decltype(&minic::exportAST),
    bool (*)(const minic::ASTNode&,
             const std::filesystem::path&,
             minic::Diagnostics&)>);
