# 骨架阶段为 INTERFACE target；加入实现文件后改为 STATIC 库：
# add_library(minic_backend STATIC
#     ...
# )
# target_link_libraries(minic_backend PUBLIC minic_common)
add_library(minic_backend INTERFACE)
target_link_libraries(minic_backend INTERFACE minic_common)
