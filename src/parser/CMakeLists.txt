# 骨架阶段为 INTERFACE target；加入实现文件后改为 STATIC 库：
# add_library(minic_parser STATIC
#     ...
# )
# target_link_libraries(minic_parser PUBLIC minic_common)
add_library(minic_parser INTERFACE)
target_link_libraries(minic_parser INTERFACE minic_common)
