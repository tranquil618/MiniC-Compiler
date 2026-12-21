add_executable(minic_runtime_tests RuntimeTests.c)
target_link_libraries(minic_runtime_tests PRIVATE minic_runtime)
add_test(NAME minic_runtime
    COMMAND ${CMAKE_COMMAND} "-Ddriver=$<TARGET_FILE:minic_runtime_tests>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/runtime.cmake")
if(MINIC_CLANG)
    add_test(NAME minic_end_to_end
        COMMAND ${CMAKE_COMMAND} "-Ddriver=$<TARGET_FILE:minic>"
            "-Dout=${CMAKE_CURRENT_BINARY_DIR}/end-to-end"
            -P tests/backend/pipeline.cmake
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    add_test(NAME minic_backend_ir
        COMMAND ${CMAKE_COMMAND} "-Ddriver=$<TARGET_FILE:minic>"
            "-Dfixtures=${PROJECT_SOURCE_DIR}/tests/fixtures"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/backend.cmake")
endif()
