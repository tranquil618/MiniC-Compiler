add_executable(minic_lexer_tests LexerTests.cpp)
target_link_libraries(minic_lexer_tests PRIVATE minic_lexer)
add_test(NAME minic_lexer_tests COMMAND minic_lexer_tests
    "${PROJECT_SOURCE_DIR}/grammar/lexer.rules"
    "${CMAKE_CURRENT_BINARY_DIR}/artifacts")
