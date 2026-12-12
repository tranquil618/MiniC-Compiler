add_executable(minic_parser_tests ParserTests.cpp)
target_link_libraries(minic_parser_tests PRIVATE minic_parser)
add_test(NAME minic_parser_tests COMMAND minic_parser_tests
    "${PROJECT_SOURCE_DIR}/grammar/parser.rules"
    "${CMAKE_CURRENT_BINARY_DIR}/artifacts")
