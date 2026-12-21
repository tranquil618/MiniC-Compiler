add_library(minic_backend STATIC Backend.cpp)
target_link_libraries(minic_backend PUBLIC minic_common)
find_program(MINIC_CLANG NAMES clang clang-23 clang-22 clang-21 clang-20 clang-19 clang-18 clang-17
    PATHS "C:/Program Files/LLVM/bin")
if(MINIC_CLANG)
    target_compile_definitions(minic_backend PRIVATE MINIC_CLANG="${MINIC_CLANG}")
endif()
target_compile_definitions(minic_backend PRIVATE MINIC_RUNTIME="${PROJECT_SOURCE_DIR}/runtime/runtime.c")
