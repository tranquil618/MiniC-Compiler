add_library(minic_lexer STATIC
    RuleReader.cpp
    RegexParser.cpp
    Automata.cpp
    DfaLexer.cpp
    LexerGenerator.cpp
    TokenExporter.cpp
)
target_link_libraries(minic_lexer PUBLIC minic_common)
if(MSVC)
    target_compile_options(minic_lexer PRIVATE /utf-8)
endif()
