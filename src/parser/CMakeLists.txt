add_library(minic_parser STATIC Grammar.cpp)
target_link_libraries(minic_parser PUBLIC minic_common)
