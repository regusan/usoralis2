add_library(sample-triangle STATIC triangle/Triangle.cpp)
target_link_libraries(sample-triangle PUBLIC usoralis)
target_include_directories(sample-triangle PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
