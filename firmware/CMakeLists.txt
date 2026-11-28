# Little World - ESP-IDF project (ESP32-P4 / Waveshare 7B)
cmake_minimum_required(VERSION 3.16)

set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

option(LW_LEGACY_FIRMWARE "Build one of the historical firmware profiles" OFF)
# Component requirements are expanded before sdkconfig is generated. Pass the
# profile through the IDF property used by both stages.
idf_build_set_property(LW_LEGACY_FIRMWARE ${LW_LEGACY_FIRMWARE})
if(NOT LW_LEGACY_FIRMWARE)
    idf_build_set_property(MINIMAL_BUILD ON)
endif()

if(DEFINED LW_DEPENDENCIES_LOCK)
    idf_build_set_property(DEPENDENCIES_LOCK "${LW_DEPENDENCIES_LOCK}")
endif()

add_compile_options(-Wno-format)
add_compile_options(-Wno-ignored-qualifiers)
add_compile_options(-Wno-attributes)
add_compile_options(-Wno-unused-function)

if(LW_LEGACY_FIRMWARE)
    set(PROJECT_VER "4.25.0")
else()
    set(PROJECT_VER "5.0.0")
endif()
project(little_world)

if(LW_LEGACY_FIRMWARE AND CONFIG_LW_BOOT_MODE_V5 OR
   NOT LW_LEGACY_FIRMWARE AND NOT CONFIG_LW_BOOT_MODE_V5)
    message(FATAL_ERROR "The firmware build profile and Kconfig startup mode differ. Use a new build directory.")
endif()
