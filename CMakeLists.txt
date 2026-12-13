cmake_minimum_required(VERSION 3.25)
project(uSoralis2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(GLM_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glm EXCLUDE_FROM_ALL)

if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS 16)
    message(FATAL_ERROR "GCC 16 or later is required for C++26 reflection")
endif()

add_library(usoralis STATIC src/Renderer.cpp)
target_include_directories(usoralis PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(usoralis PUBLIC glm::glm-header-only)
target_compile_features(usoralis PUBLIC cxx_std_26)
target_compile_options(usoralis PUBLIC -freflection)

file(GLOB_RECURSE USORALIS_FORMAT_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.inl"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.inl"
    "${CMAKE_CURRENT_SOURCE_DIR}/example/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/example/*.cpp"
)

find_program(CLANG_FORMAT_EXECUTABLE NAMES clang-format-22 clang-format)
if(CLANG_FORMAT_EXECUTABLE)
    add_custom_target(format
        COMMAND ${CLANG_FORMAT_EXECUTABLE} -i ${USORALIS_FORMAT_FILES}
        COMMAND_EXPAND_LISTS
        VERBATIM
    )
    add_custom_target(format-check
        COMMAND ${CLANG_FORMAT_EXECUTABLE} --dry-run --Werror ${USORALIS_FORMAT_FILES}
        COMMAND_EXPAND_LISTS
        VERBATIM
    )
else()
    message(STATUS "clang-format was not found; format targets are disabled")
endif()

include(CTest)
add_subdirectory(example/bmp)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
