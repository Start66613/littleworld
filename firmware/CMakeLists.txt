# Little World - ESP-IDF project (ESP32-P4 / Waveshare 7B)
cmake_minimum_required(VERSION 3.16)

set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

if(DEFINED LW_DEPENDENCIES_LOCK)
    idf_build_set_property(DEPENDENCIES_LOCK "${LW_DEPENDENCIES_LOCK}")
endif()

add_compile_options(-Wno-format)
add_compile_options(-Wno-ignored-qualifiers)
add_compile_options(-Wno-attributes)
add_compile_options(-Wno-unused-function)

set(PROJECT_VER "4.25.0")
project(little_world)
