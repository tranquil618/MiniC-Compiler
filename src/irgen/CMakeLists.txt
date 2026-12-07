# 骨架阶段为 INTERFACE target；加入实现文件后改为 STATIC 库：
# add_library(minic_irgen STATIC
#     ...
# )
# target_link_libraries(minic_irgen PUBLIC minic_common)
add_library(minic_irgen INTERFACE)
target_link_libraries(minic_irgen INTERFACE minic_common)
