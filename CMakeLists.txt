cmake_minimum_required(VERSION 3.16)
project(MiniCCompiler LANGUAGES C CXX)

if(MSVC)
    add_compile_options(/utf-8)
endif()

add_library(minic_common INTERFACE)
target_include_directories(minic_common INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(minic_common INTERFACE cxx_std_17)

add_subdirectory(src/lexer)
add_subdirectory(src/parser)
add_subdirectory(src/semantic)
add_subdirectory(src/irgen)
add_subdirectory(src/backend)

add_library(minic_runtime STATIC runtime/runtime.c)
target_include_directories(minic_runtime PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/runtime")
target_compile_features(minic_runtime PRIVATE c_std_11)

add_executable(minic src/main.cpp)
target_link_libraries(minic PRIVATE
    minic_lexer minic_parser minic_semantic minic_irgen minic_backend)
target_compile_definitions(minic PRIVATE
    MINIC_DEFAULT_LEXER_RULES="${CMAKE_CURRENT_SOURCE_DIR}/grammar/lexer.rules"
    MINIC_DEFAULT_PARSER_RULES="${CMAKE_CURRENT_SOURCE_DIR}/grammar/parser.rules")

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
    add_test(NAME minic_frontend
        COMMAND ${CMAKE_COMMAND} "-Ddriver=$<TARGET_FILE:minic>"
            "-Dout=${CMAKE_CURRENT_BINARY_DIR}/tests/frontend"
            -P tests/integration/frontend.cmake
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

    add_subdirectory(tests/lexer)
    add_subdirectory(tests/parser)
    add_subdirectory(tests/semantic)
    add_subdirectory(tests/irgen)
    add_subdirectory(tests/backend)
endif()
