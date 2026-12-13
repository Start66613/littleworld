cmake_minimum_required(VERSION 3.16)
project(little_world_host C)

set(CMAKE_C_STANDARD 11)
include(CTest)
find_package(Threads REQUIRED)
option(LW_BUILD_LEGACY_HOST "Build the historical V4 simulator regressions" OFF)

set(LVGL_DIR "${CMAKE_CURRENT_LIST_DIR}/../firmware/managed_components/lvgl__lvgl" CACHE PATH "Pinned LVGL 9.5.0 source")
if(NOT EXISTS "${LVGL_DIR}/lvgl.h")
    message(FATAL_ERROR "LVGL not found at ${LVGL_DIR}; build the firmware once so the component manager fetches it")
endif()
file(READ "${LVGL_DIR}/lv_version.h" LVGL_VERSION_HEADER)
if(NOT LVGL_VERSION_HEADER MATCHES "LVGL_VERSION_MAJOR 9" OR
   NOT LVGL_VERSION_HEADER MATCHES "LVGL_VERSION_MINOR 5" OR
   NOT LVGL_VERSION_HEADER MATCHES "LVGL_VERSION_PATCH 0")
    message(FATAL_ERROR "Little World requires pinned LVGL 9.5.0")
endif()

set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_LIST_DIR}/lv_conf.h" CACHE PATH "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
set(LV_BUILD_LVGL_H_SIMPLE_INCLUDE ON CACHE BOOL "" FORCE)
add_subdirectory("${LVGL_DIR}" lvgl_build EXCLUDE_FROM_ALL)

file(GLOB LW_UI_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_ui/src/*.c")
list(FILTER LW_UI_SOURCES EXCLUDE REGEX "/lw_v5[^/]*[.]c$")
list(FILTER LW_UI_SOURCES EXCLUDE REGEX "/lw_v6[^/]*[.]c$")
file(GLOB LW_UI_ARCADE_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_ui/src/arcade/*.c")
file(GLOB LW_UI_FONTS "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_ui/fonts/*.c")
file(GLOB LW_CORE_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_core/src/*.c")
file(GLOB ARCADE_CORE_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/arcade_core/src/*.c")
file(GLOB LW_DUO_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_duo/src/*.c")
file(GLOB LW_ENGINE_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_engine/src/*.c")
set(LW_RPG_SOURCES ../rpg/src/lw_rpg.c ../rpg/src/lw_rpg_save.c ../rpg/data/lw_rpg_home.c)

add_library(HostRuntime STATIC host_runtime.c)
if(WIN32)
    target_link_libraries(HostRuntime PUBLIC psapi)
endif()

set(LW_COMPONENTS "../firmware/components")
set(LW6 "${LW_COMPONENTS}/lw_ui/src")
set(LW6_SOURCES
    ${LW6}/lw_v6_bank.c
    ${LW6}/r5_tiles.c
    ${LW6}/lw_v6_rooms.c
    ${LW6}/lw_v6_rooms_assets.c
    ${LW6}/lw_v6_rooms_geometry.c
    ${LW6}/lw_v6_rooms_kitchen.c
    ${LW6}/lw_v6_rooms_fixtures.c
    ${LW6}/lw_v6_rooms_font.c
    ${LW6}/lw_v6_provider.c
    ${LW6}/lw_v6_library.c
    ${LW6}/lw_v6_reader.c
    ${LW6}/lw_v6_reader_font.c
    ${LW6}/lw_v6_memory.c
    ${LW6}/lw_v6_store.c
    ${LW6}/lw_v6_planner.c
    ${LW6}/lw_v6_life.c
    ${LW6}/lw_v6_io.c
    ${LW6}/lw_v6_cast.c
    ${LW6}/lw_v6_journal.c
    ${LW6}/lw_v6_runtime.c)
add_executable(LittleWorldAnniversary
    ${LW6_SOURCES}
    main_v5_host.c v6_host.c v5_host_test.c v51_host_perf.c host_display.c host_platform.c
    ${LW_COMPONENTS}/lw_ui/src/lw_assets.c
    ${LW_COMPONENTS}/lw_ui/src/lw_pack.c
    ${LW_COMPONENTS}/lw_ui/src/lw_sprite.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v51_controls.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v51_gift.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v51_glass.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v51_motion.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v51_perf.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v51_ime.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v51_pinyin_dict.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v52_lighting.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v51_room.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v52_resident_motion.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v52_resident_interaction.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v52_resident_link.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v52_effects.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v52_scene_audio.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v52_wardrobe.c
    ${LW_COMPONENTS}/lw_backend/src/lw_sfx.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v52_weather_art.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v51_courtyard.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v5.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v5_photo.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v5_reminders.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v5_reminders_ui.c
    ${LW_COMPONENTS}/lw_ui/src/lw_ui_clock.c
    ${LW_COMPONENTS}/lw_core/src/lw_time.c
    ${LW_COMPONENTS}/lw_core/src/lw_state.c
    ${LW_COMPONENTS}/lw_core/src/lw_pet.c
    ${LW_COMPONENTS}/lw_core/src/lw_platform.c
    ${LW_COMPONENTS}/lw_core/src/lw_path.c
    ${LW_COMPONENTS}/lw_core/src/lw_fault.c
    ${LW_COMPONENTS}/lw_content/src/lw_content.c
    ${LW_COMPONENTS}/lw_environment/src/lw_environment.c
${LW_COMPONENTS}/lw_storage/src/lw_storage.c
    ${LW_COMPONENTS}/lw_system/src/lw_system.c
    ${LW_COMPONENTS}/lw_engine/src/lw_day.c
    ${LW_UI_FONTS})
target_include_directories(LittleWorldAnniversary PRIVATE
    .
    ${LW_COMPONENTS}/lw_ui/include ${LW_COMPONENTS}/lw_ui/src
    ${LW_COMPONENTS}/lw_core/include ${LW_COMPONENTS}/lw_content/include
    ${LW_COMPONENTS}/lw_storage/include ${LW_COMPONENTS}/lw_system/include
    ${LW_COMPONENTS}/lw_engine/include
    ${LW_COMPONENTS}/lw_environment/include
    ${LW_COMPONENTS}/lw_weather/include ${LW_COMPONENTS}/lw_backend/include
    ${LW_COMPONENTS}/lw_net/include)
target_compile_definitions(LittleWorldAnniversary PRIVATE LV_CONF_INCLUDE_SIMPLE LV_LVGL_H_INCLUDE_SIMPLE
    LW_PUBLIC_ROOM_ROOT="${CMAKE_CURRENT_LIST_DIR}/../dist/littleworld-v4-sd/littleworld")
target_link_libraries(LittleWorldAnniversary PRIVATE lvgl HostRuntime Threads::Threads)
if(WIN32)
    target_sources(LittleWorldAnniversary PRIVATE win_display.c)
    target_link_libraries(LittleWorldAnniversary PRIVATE user32 gdi32 ws2_32)
else()
    target_link_libraries(LittleWorldAnniversary PRIVATE m)
endif()
if(MSVC)
    target_compile_options(LittleWorldAnniversary PRIVATE /utf-8)
endif()

if(LW_BUILD_LEGACY_HOST)
add_executable(LittleWorld
    main_host.c
    auto_host.c
    clock_settings_test.c
    ui_v2_test.c
    pixel_pack.c
    pixel_duo_host.c
    os_host.c
    ../firmware/components/lw_storage/src/lw_storage.c
    ../firmware/components/lw_system/src/lw_system.c
    host_display.c
    host_platform.c
    ${LW_UI_SOURCES}
    ${LW_UI_ARCADE_SOURCES}
    ${LW_UI_FONTS}
    ${LW_CORE_SOURCES}
    ${LW_RPG_SOURCES}
    ${ARCADE_CORE_SOURCES}
    ${LW_DUO_SOURCES}
    ${LW_ENGINE_SOURCES})

target_include_directories(LittleWorld PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_ui/include"
    "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_ui/src"
    "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_engine/include"
    "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_core/include"
    "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/arcade_core/include"
    "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_duo/include"
    "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_system/include"
    "${CMAKE_CURRENT_LIST_DIR}/../firmware/components/lw_storage/include"
    "${CMAKE_CURRENT_LIST_DIR}/../rpg/include"
    "${CMAKE_CURRENT_LIST_DIR}/../rpg/data"
    "${LVGL_DIR}")

target_compile_definitions(LittleWorld PRIVATE LV_CONF_INCLUDE_SIMPLE LV_LVGL_H_INCLUDE_SIMPLE)

if(WIN32)
    target_sources(LittleWorld PRIVATE win_display.c)
    target_link_libraries(LittleWorld PRIVATE user32 gdi32)
else()
    target_link_libraries(LittleWorld PRIVATE m)
endif()
target_link_libraries(LittleWorld PRIVATE lvgl HostRuntime Threads::Threads)

if(MSVC)
    target_compile_options(LittleWorld PRIVATE /utf-8)
endif()
# V4.5 P0: sprite draw-cost benchmark. Measures the LVGL software draw cost of
# one sprite frame with and without a content-bbox clip, so the P0 decision is
# backed by numbers from the same renderer the device runs instead of by
# arithmetic on pixel counts. No SD card, no pack file, no asset cache.
add_executable(RenderBench render_bench.c)
target_include_directories(RenderBench PRIVATE "${LVGL_DIR}")
target_compile_definitions(RenderBench PRIVATE LV_CONF_INCLUDE_SIMPLE LV_LVGL_H_INCLUDE_SIMPLE)
target_link_libraries(RenderBench PRIVATE lvgl HostRuntime)

# V4.5 P0: the baked-pack claim is "same picture, cheaper draw". This proves the
# first half by rendering the shipped frame and the baked frame through the same
# renderer and diffing the framebuffer; a nonzero diff means the bake does not
# reproduce LVGL's fixed-point mapping and must not ship.
add_executable(PrescaleVerify prescale_verify.c)
target_include_directories(PrescaleVerify PRIVATE "${LVGL_DIR}")
target_compile_definitions(PrescaleVerify PRIVATE LV_CONF_INCLUDE_SIMPLE LV_LVGL_H_INCLUDE_SIMPLE)
target_link_libraries(PrescaleVerify PRIVATE lvgl HostRuntime)

endif()

add_executable(StorageTests ../tests/host/test_storage.c ../firmware/components/lw_storage/src/lw_storage.c ../firmware/components/lw_core/src/lw_fault.c ../firmware/components/lw_core/src/lw_path.c)
target_include_directories(StorageTests PRIVATE ../firmware/components/lw_storage/include ../firmware/components/lw_core/include)
target_link_libraries(StorageTests PRIVATE Threads::Threads)
if(MSVC)
    target_compile_options(StorageTests PRIVATE /W4 /WX /utf-8 /D_CRT_SECURE_NO_WARNINGS)
endif()
add_executable(RPGModelTests ../tests/host/test_rpg.c ${LW_RPG_SOURCES})
target_include_directories(RPGModelTests PRIVATE ../rpg/include ../rpg/data)
if(MSVC)
    target_compile_options(RPGModelTests PRIVATE /W4 /WX /utf-8 /D_CRT_SECURE_NO_WARNINGS)
endif()

add_executable(PixelDuoModelTests ../tests/host/test_lw_duo.c ${LW_DUO_SOURCES})
target_include_directories(PixelDuoModelTests PRIVATE ../firmware/components/lw_duo/include)
if(NOT WIN32)
    target_link_libraries(PixelDuoModelTests PRIVATE m)
endif()
if(MSVC)
    target_compile_options(PixelDuoModelTests PRIVATE /W4 /WX /utf-8)
endif()
add_executable(SystemModelTests ../tests/host/test_lw_system.c ../firmware/components/lw_system/src/lw_system.c ${LW_CORE_SOURCES})
target_include_directories(SystemModelTests PRIVATE ../firmware/components/lw_system/include ../firmware/components/lw_core/include)
if(MSVC)
    target_compile_options(SystemModelTests PRIVATE /W4 /WX /utf-8 /D_CRT_SECURE_NO_WARNINGS)
endif()

add_executable(AnniversaryReminderTests ../tests/host/test_lw_v5_reminders.c
    ${LW_COMPONENTS}/lw_ui/src/lw_v5_reminders.c
    ${LW_COMPONENTS}/lw_content/src/lw_content.c
    ${LW_COMPONENTS}/lw_core/src/lw_platform.c
    ${LW_COMPONENTS}/lw_core/src/lw_time.c
    ${LW_COMPONENTS}/lw_core/src/lw_path.c)
target_include_directories(AnniversaryReminderTests PRIVATE ${LW_COMPONENTS}/lw_core/include
    ${LW_COMPONENTS}/lw_ui/src ${LW_COMPONENTS}/lw_content/include)
if(MSVC)
    target_compile_options(AnniversaryReminderTests PRIVATE /W4 /utf-8 /D_CRT_SECURE_NO_WARNINGS)
endif()

set(LW_V5_SAMPLE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../dist/littleworld-v5-sd/littleworld" CACHE PATH "Public sample card directory")
set(LW_V51_SAMPLE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../dist/littleworld-v51-sd/littleworld" CACHE PATH "Our Little Home public sample card directory")
if(BUILD_TESTING)
    add_executable(V6LibraryTests ../tests/host/test_v6_library.c ${LW6}/lw_v6_library.c)
    add_executable(V6RoomsTests ../tests/host/test_v6_rooms_geometry.c ${LW6}/lw_v6_rooms_geometry.c)
    add_executable(V6ReaderView ../tests/host/test_v6_library_view.c host_display.c
        ${LW6}/lw_v6_reader.c ${LW6}/lw_v6_reader_font.c ${LW6}/lw_v6_library.c ${LW_UI_FONTS})
    target_link_libraries(V6ReaderView PRIVATE lvgl HostRuntime Threads::Threads)
    if(NOT WIN32)
        target_link_libraries(V6ReaderView PRIVATE m)
    endif()
    add_executable(V6ProviderTests ../tests/host/test_v6_provider.c ${LW6}/lw_v6_provider.c)
    target_link_libraries(V6ProviderTests PRIVATE Threads::Threads)
    if(WIN32)
        target_link_libraries(V6ProviderTests PRIVATE ws2_32)
    endif()
    add_executable(V6LifeTests ../tests/host/test_v6_life.c
        ${LW6}/lw_v6_life.c ${LW6}/lw_v6_planner.c ${LW6}/lw_v6_memory.c ${LW6}/lw_v6_store.c
        ${LW6}/lw_v6_rooms_geometry.c ${LW6}/lw_v6_rooms_kitchen.c ${LW6}/lw_v6_bank.c
        ${LW6}/r5_tiles.c
        ${LW6}/lw_v6_provider.c ${LW6}/lw_v6_library.c
        ${LW_COMPONENTS}/lw_core/src/lw_state.c ${LW_COMPONENTS}/lw_core/src/lw_time.c
        ${LW_COMPONENTS}/lw_core/src/lw_pet.c ${LW_COMPONENTS}/lw_core/src/lw_platform.c)
    target_include_directories(V6LifeTests PRIVATE ${LW_COMPONENTS}/lw_core/include)
    target_link_libraries(V6LifeTests PRIVATE Threads::Threads)
    if(WIN32)
        target_link_libraries(V6LifeTests PRIVATE ws2_32)
    endif()
    add_test(NAME v6-life-recovery COMMAND V6LifeTests "${CMAKE_CURRENT_BINARY_DIR}")
    foreach(target V6RoomsTests V6LibraryTests V6ReaderView V6ProviderTests V6LifeTests)
        target_include_directories(${target} PRIVATE . ${LW6} ${LW_COMPONENTS}/lw_ui/include)
        if(MSVC)
            target_compile_options(${target} PRIVATE /utf-8 /W4)
        endif()
    endforeach()
    add_test(NAME v6-shelf-recovery COMMAND V6LibraryTests "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME v6-room-floor COMMAND V6RoomsTests)
    add_executable(V6BankTests ../tests/host/test_v6_bank.c ${LW_COMPONENTS}/lw_ui/src/lw_v6_bank.c
        ${LW6}/r5_tiles.c
        ${LW_COMPONENTS}/lw_core/src/lw_state.c ${LW_COMPONENTS}/lw_core/src/lw_time.c
        ${LW_COMPONENTS}/lw_core/src/lw_pet.c ${LW_COMPONENTS}/lw_core/src/lw_platform.c)
    target_include_directories(V6BankTests PRIVATE ${LW_COMPONENTS}/lw_ui/src ${LW_COMPONENTS}/lw_core/include)
    if(MSVC)
        target_compile_options(V6BankTests PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME v6-motion-bounds COMMAND V6BankTests)
    add_executable(V52LightingTests "../tests/host/test_lw_v52_lighting.c"
        ${LW_COMPONENTS}/lw_ui/src/lw_v52_lighting.c)
    target_include_directories(V52LightingTests PRIVATE ${LW_COMPONENTS}/lw_ui/src)
    add_test(NAME sprite-lighting-model COMMAND V52LightingTests)
    add_executable(V52SceneAudioTests "../tests/host/test_lw_v52_scene_audio.c"
        ${LW_COMPONENTS}/lw_ui/src/lw_v52_scene_audio.c)
    target_include_directories(V52SceneAudioTests PRIVATE ${LW_COMPONENTS}/lw_ui/src
        ${LW_COMPONENTS}/lw_backend/include ${LW_COMPONENTS}/lw_environment/include)
    add_test(NAME weather-scene-audio COMMAND V52SceneAudioTests)
    add_test(NAME anniversary-reminders COMMAND AnniversaryReminderTests)
    add_executable(V52DuoLifeTests ../tests/host/test_lw_v52_duo_life.c
        ${LW_COMPONENTS}/lw_core/src/lw_platform.c ${LW_COMPONENTS}/lw_core/src/lw_state.c
        ${LW_COMPONENTS}/lw_core/src/lw_pet.c ${LW_COMPONENTS}/lw_core/src/lw_time.c)
    target_include_directories(V52DuoLifeTests PRIVATE
        ${LW_COMPONENTS}/lw_core/include ${LW_COMPONENTS}/lw_ui/src)
    if(MSVC)
        target_compile_options(V52DuoLifeTests PRIVATE /W4 /utf-8)
    endif()
    add_test(NAME offline-duo-life COMMAND V52DuoLifeTests)
    add_executable(V52DuoAiTests ../tests/host/test_lw_v52_duo_ai.c)
    target_include_directories(V52DuoAiTests PRIVATE ${LW_COMPONENTS}/lw_ui/src)
    if(MSVC)
        target_compile_options(V52DuoAiTests PRIVATE /W4 /utf-8)
    endif()
    add_test(NAME resident-ai-bridge-mock COMMAND V52DuoAiTests)
    add_executable(V52WardrobeTests ../tests/host/test_lw_v52_wardrobe.c
        ${LW_COMPONENTS}/lw_ui/src/lw_v52_wardrobe.c
        ${LW_COMPONENTS}/lw_environment/src/lw_environment.c)
    target_include_directories(V52WardrobeTests PRIVATE
        ${LW_COMPONENTS}/lw_ui/include ${LW_COMPONENTS}/lw_environment/include)
    if(MSVC)
        target_compile_options(V52WardrobeTests PRIVATE /W4 /utf-8)
    endif()
    add_test(NAME weather-wardrobe-chooser COMMAND V52WardrobeTests)
    add_executable(V52ResidentMotionTests ../tests/host/test_lw_v52_resident_motion.c
        ${LW_COMPONENTS}/lw_ui/src/lw_v52_resident_motion.c)
    target_include_directories(V52ResidentMotionTests PRIVATE ${LW_COMPONENTS}/lw_ui/src ${LW_COMPONENTS}/lw_ui/include)
    if(MSVC)
        target_compile_options(V52ResidentMotionTests PRIVATE /W4 /utf-8)
    endif()
    add_test(NAME resident-motion-planner COMMAND V52ResidentMotionTests)
    add_executable(V52ResidentInteractionTests ../tests/host/test_lw_v52_resident_interaction.c
        ${LW_COMPONENTS}/lw_ui/src/lw_v52_resident_interaction.c
        ${LW_COMPONENTS}/lw_ui/src/lw_v52_resident_motion.c)
    target_include_directories(V52ResidentInteractionTests PRIVATE ${LW_COMPONENTS}/lw_ui/src ${LW_COMPONENTS}/lw_ui/include)
    if(MSVC)
        target_compile_options(V52ResidentInteractionTests PRIVATE /W4 /utf-8)
    endif()
    add_test(NAME resident-book-interaction COMMAND V52ResidentInteractionTests)
    add_test(NAME storage COMMAND StorageTests "${CMAKE_CURRENT_BINARY_DIR}/storage-fixtures")
    add_test(NAME rpg COMMAND RPGModelTests)
    add_test(NAME duo COMMAND PixelDuoModelTests)
    add_test(NAME system COMMAND SystemModelTests)
    add_test(NAME anniversary-live-clock COMMAND LittleWorldAnniversary --capture -
        "${CMAKE_CURRENT_BINARY_DIR}/anniversary-live")
    add_test(NAME anniversary-empty COMMAND LittleWorldAnniversary --test -
        "${CMAKE_CURRENT_BINARY_DIR}/anniversary-empty")
    add_test(NAME our-little-home-empty COMMAND LittleWorldAnniversary --home-test -
        "${CMAKE_CURRENT_BINARY_DIR}/home-empty")
    add_test(NAME live-weather-empty COMMAND LittleWorldAnniversary --weather-test -
        "${CMAKE_CURRENT_BINARY_DIR}/weather-empty")
    if(EXISTS "${LW_V51_SAMPLE_ROOT}/content.lwcx")
        add_test(NAME live-weather-courtyard COMMAND LittleWorldAnniversary --weather-test
            "${LW_V51_SAMPLE_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/weather-courtyard")
        add_test(NAME our-little-home-performance COMMAND LittleWorldAnniversary --home-perf
            "${LW_V51_SAMPLE_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/home-performance")
        add_test(NAME our-little-home-gift COMMAND LittleWorldAnniversary --home-test "${LW_V51_SAMPLE_ROOT}"
            "${CMAKE_CURRENT_BINARY_DIR}/home-gift")
        find_package(Python3 QUIET COMPONENTS Interpreter)
        if(Python3_Interpreter_FOUND AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
           CMAKE_GENERATOR STREQUAL "Unix Makefiles" AND
           EXISTS "${CMAKE_CURRENT_LIST_DIR}/../dist/littleworld-v51-sd/littleworld/courtyard-night.lwr")
            add_test(NAME courtyard-scene-io-cancel COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_LIST_DIR}/../tools/run_courtyard_io_probe.py"
                "${CMAKE_CURRENT_BINARY_DIR}")
        endif()
        if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_CURRENT_LIST_DIR}/../dist/littleworld-v52-weather/littleworld/weather/courtyard-clear-day-vine.lwfa")
            add_test(NAME our-little-home-weather-card COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_LIST_DIR}/../tools/run_v52_yard_card_test.py"
                "$<TARGET_FILE:LittleWorldAnniversary>" "${CMAKE_CURRENT_BINARY_DIR}/weather-card")
        endif()
    endif()
    if(EXISTS "${LW_V5_SAMPLE_ROOT}/content.lwcx")
        add_test(NAME anniversary-content COMMAND LittleWorldAnniversary --test "${LW_V5_SAMPLE_ROOT}"
            "${CMAKE_CURRENT_BINARY_DIR}/anniversary-content")
        set(corrupt_card "${CMAKE_CURRENT_BINARY_DIR}/anniversary-corrupt-card")
        file(COPY "${LW_V5_SAMPLE_ROOT}/" DESTINATION "${corrupt_card}")
        file(WRITE "${corrupt_card}/photos/80000000-0000-4000-8000-000000000004.lwph" "LWPH0001")
        add_test(NAME anniversary-corrupt-photo COMMAND LittleWorldAnniversary --test "${corrupt_card}"
            "${CMAKE_CURRENT_BINARY_DIR}/anniversary-corrupt")
        set_tests_properties(anniversary-corrupt-photo PROPERTIES ENVIRONMENT "LW_TEST_CORRUPT_PHOTO=1")
    endif()
    if(LW_BUILD_LEGACY_HOST)
        add_test(NAME simulator-ui COMMAND LittleWorld --ui-v2-test "${CMAKE_CURRENT_BINARY_DIR}/ui-technical")
        add_test(NAME simulator-legacy COMMAND LittleWorld --auto "${CMAKE_CURRENT_BINARY_DIR}/ui-legacy")
        add_test(NAME simulator-os COMMAND LittleWorld --os-v2-test - "${CMAKE_CURRENT_BINARY_DIR}/ui-os")
        set_tests_properties(simulator-ui simulator-legacy simulator-os PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.."
            ENVIRONMENT "LW_FAKE_TIME=15:04"
            TIMEOUT 240)
    endif()
endif()
