cmake_minimum_required(VERSION 3.16)
project(MiniCCompiler LANGUAGES CXX)

add_library(minic_common INTERFACE)
target_include_directories(minic_common INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(minic_common INTERFACE cxx_std_17)

foreach(module IN ITEMS lexer parser semantic irgen backend)
    add_library(minic_${module} INTERFACE)
    target_link_libraries(minic_${module} INTERFACE minic_common)
endforeach()

add_executable(minic src/main.cpp)
target_link_libraries(minic PRIVATE
    minic_lexer minic_parser minic_semantic minic_irgen minic_backend)

include(CTest)
if(BUILD_TESTING)
    add_executable(minic_header_contract
        tests/contract/main.cpp
        tests/contract/AST.cpp
        tests/contract/Backend.cpp
        tests/contract/Diagnostic.cpp
        tests/contract/IRGenerator.cpp
        tests/contract/Lexer.cpp
        tests/contract/LexerGenerator.cpp
        tests/contract/Parser.cpp
        tests/contract/ParserGenerator.cpp
        tests/contract/SemanticAnalyzer.cpp
        tests/contract/SourceLocation.cpp
        tests/contract/Token.cpp)
    target_link_libraries(minic_header_contract PRIVATE minic_common)
    add_test(NAME minic_header_contract COMMAND minic_header_contract)
endif()
