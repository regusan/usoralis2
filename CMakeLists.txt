cmake_minimum_required(VERSION 3.25)
option(USORALIS_PICO "Build RP2350 firmware" OFF)
if(USORALIS_PICO)
    set(PICO_BOARD pico2 CACHE STRING "Pico board")
    set(PICO_CXX_ENABLE_EXCEPTIONS 1)
    set(PICO_CXX_ENABLE_RTTI 1)
    include(cmake/pico_sdk_import.cmake)
    project(uSoralis2 LANGUAGES C CXX ASM)
    pico_sdk_init()
else()
    project(uSoralis2 LANGUAGES CXX)
endif()

option(USORALIS_STATIC_ANALYSIS "Configure Clang-only static analysis (not runnable)" OFF)
if(USORALIS_PICO AND USORALIS_STATIC_ANALYSIS)
    message(FATAL_ERROR "Static analysis is a Host-only configuration")
endif()
if(USORALIS_STATIC_ANALYSIS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "Static analysis requires Clang")
    endif()
    set(CMAKE_CXX_STANDARD 23)
else()
    if(CMAKE_VERSION VERSION_LESS 3.30)
        message(FATAL_ERROR "CMake 3.30 or later is required for cxx_std_26")
    endif()
    set(CMAKE_CXX_STANDARD 26)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(GLM_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glm EXCLUDE_FROM_ALL)

if(NOT USORALIS_STATIC_ANALYSIS AND (NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS 16))
    message(FATAL_ERROR "GCC 16 or later is required for C++26 reflection")
endif()

add_library(usoralis-pixel-formats INTERFACE)
target_include_directories(usoralis-pixel-formats INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

add_library(usoralis STATIC src/Renderer.cpp)
target_link_libraries(usoralis PUBLIC usoralis-pixel-formats glm::glm-header-only)
if(USORALIS_STATIC_ANALYSIS)
    target_compile_features(usoralis PUBLIC cxx_std_23)
    target_compile_definitions(usoralis PUBLIC USORALIS_STATIC_ANALYSIS)
else()
    target_compile_features(usoralis PUBLIC cxx_std_26)
    target_compile_options(usoralis PUBLIC -freflection)
endif()

file(GLOB_RECURSE USORALIS_FORMAT_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.inl"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/backend/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/backend/*.cpp"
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

if(USORALIS_STATIC_ANALYSIS)
    find_program(CLANG_TIDY_EXECUTABLE NAMES clang-tidy-22 REQUIRED)
    add_custom_target(tidy
        COMMAND ${CLANG_TIDY_EXECUTABLE} -p ${CMAKE_BINARY_DIR}
            ${CMAKE_CURRENT_SOURCE_DIR}/src/Renderer.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/example/bmp/main.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/example/bmp/Bunny.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/AttributeCheck.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/TriangleRasterizerCheck.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/GradientCheck.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/DiscardCheck.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/RasterBench.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/BufferCheck.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/TextureVqCheck.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/TextureVqMipCheck.cpp
        VERBATIM
    )
endif()

if(USORALIS_PICO)
    add_subdirectory(backend/pico)
    add_subdirectory(example/pico)
else()
    include(CTest)
    add_subdirectory(example/bmp)
    if(BUILD_TESTING)
        add_subdirectory(tests)
    endif()
endif()

# 静的解析用のダミー実装は実行用ターゲットとしてビルドしない。
if(USORALIS_STATIC_ANALYSIS)
    set_target_properties(usoralis usoralis-bmp usoralis-bunny PROPERTIES EXCLUDE_FROM_ALL TRUE)
    if(BUILD_TESTING)
        set_target_properties(usoralis-raster-bench usoralis-attribute-check usoralis-gradient-check usoralis-buffer-check usoralis-discard-check usoralis-triangle-rasterizer-check usoralis-texture-vq-check usoralis-texture-vq-mip-check
            PROPERTIES EXCLUDE_FROM_ALL TRUE)
    endif()
endif()
