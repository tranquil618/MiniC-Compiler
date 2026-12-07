# 骨架阶段为 INTERFACE target；加入实现文件后改为 STATIC 库：
# add_library(minic_lexer STATIC
#     ...
# )
# target_link_libraries(minic_lexer PUBLIC minic_common)
add_library(minic_lexer INTERFACE)
target_link_libraries(minic_lexer INTERFACE minic_common)
