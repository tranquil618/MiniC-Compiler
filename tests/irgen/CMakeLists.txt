add_executable(minic_irgen_tests IRGeneratorTests.cpp)
target_link_libraries(minic_irgen_tests PRIVATE minic_irgen)
add_test(NAME minic_irgen_tests COMMAND minic_irgen_tests)

add_executable(minic_c_pipeline_tests PipelineTests.cpp)
target_link_libraries(minic_c_pipeline_tests PRIVATE
    minic_lexer minic_parser minic_semantic minic_irgen)
if(MSVC)
    target_compile_options(minic_c_pipeline_tests PRIVATE /utf-8)
endif()
add_test(NAME minic_c_pipeline_tests COMMAND minic_c_pipeline_tests
    "${PROJECT_SOURCE_DIR}/grammar/lexer.rules"
    "${PROJECT_SOURCE_DIR}/grammar/parser.rules"
    "${PROJECT_SOURCE_DIR}/examples/sum_even.mc")
