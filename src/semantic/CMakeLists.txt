# 骨架阶段为 INTERFACE target；加入实现文件后改为 STATIC 库：
# add_library(minic_semantic STATIC
#     ...
# )
# target_link_libraries(minic_semantic PUBLIC minic_common)
add_library(minic_semantic INTERFACE)
target_link_libraries(minic_semantic INTERFACE minic_common)
