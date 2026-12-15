# VoltaSeq for handhelds: the 640x480 pad-driven sequencer, the SDL2 program ("voltaseq") and the tests.
#
#   cmake -S handheld -B build/handheld
#   cmake --build build/handheld
#   ctest --test-dir build/handheld --output-on-failure
#
# Needs a C++20 compiler and, for the program itself, the SDL2 development files
# (Debian/Ubuntu: libsdl2-dev). Without SDL2 the program is skipped: the tests and the screenshot
# tool (voltaseq_shots) still build.

cmake_minimum_required(VERSION 3.16)
project(voltaseq_handheld LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(VOLTASEQ_BUILD_HOST  "Build the SDL2 program 'voltaseq' (needs the SDL2 development files)" ON)
option(VOLTASEQ_BUILD_TESTS "Build the tests and register them with ctest" ON)

if(MSVC)
    set(VS_WARNINGS /utf-8 /W3)
else()
    set(VS_WARNINGS -Wall -Wextra)
endif()

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------- modules copied from Kerf

add_library(kerf_shared STATIC
    kerf/canvas.cpp
    kerf/png_writer.cpp
    kerf/input.cpp
    kerf/midi_io.cpp)
target_include_directories(kerf_shared PUBLIC kerf third_party)
target_link_libraries(kerf_shared PUBLIC Threads::Threads)
if(WIN32)
    target_link_libraries(kerf_shared PUBLIC winmm)
endif()

# ------------------------------------------------------------------------------------- VoltaSeq

add_library(voltaseq_core STATIC
    src/json.cpp
    src/zip.cpp
    src/project.cpp
    src/sequencer.cpp
    src/player.cpp
    src/studio.cpp
    src/studio_draw.cpp)
target_include_directories(voltaseq_core PUBLIC src)
target_link_libraries(voltaseq_core PUBLIC kerf_shared)
target_compile_options(voltaseq_core PRIVATE ${VS_WARNINGS})

# Renders the screens to PNG files without a window (for looking at the UI and for the docs).
add_executable(voltaseq_shots src/main_shots.cpp)
target_link_libraries(voltaseq_shots PRIVATE voltaseq_core)

if(VOLTASEQ_BUILD_HOST)
    find_package(SDL2 QUIET)

    if(SDL2_FOUND)
        add_executable(voltaseq src/main.cpp kerf/sdl_input.cpp)
        target_link_libraries(voltaseq PRIVATE voltaseq_core SDL2::SDL2)
        target_compile_options(voltaseq PRIVATE ${VS_WARNINGS})
    else()
        message(WARNING "SDL2 not found: the program 'voltaseq' is skipped.")
    endif()
endif()

# ----------------------------------------------------------------------------------------- tests

if(VOLTASEQ_BUILD_TESTS)
    enable_testing()

    add_library(voltaseq_test_main STATIC tests/test_main.cpp)
    target_include_directories(voltaseq_test_main PUBLIC tests)

    add_executable(voltaseq_tests
        tests/test_json.cpp
        tests/test_zip.cpp
        tests/test_project.cpp
        tests/test_sequencer.cpp
        tests/test_studio.cpp)
    target_link_libraries(voltaseq_tests PRIVATE voltaseq_core voltaseq_test_main)
    target_compile_options(voltaseq_tests PRIVATE ${VS_WARNINGS})
    add_test(NAME voltaseq COMMAND voltaseq_tests)

    # Kerf's own tests of the USB MIDI code, kept with the copy.
    add_executable(kerf_usb_midi_tests tests/kerf/test_usb_midi.cpp)
    target_link_libraries(kerf_usb_midi_tests PRIVATE kerf_shared voltaseq_test_main)
    target_include_directories(kerf_usb_midi_tests PRIVATE tests/kerf)
    add_test(NAME kerf_usb_midi COMMAND kerf_usb_midi_tests)

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(kerf_usb_io_tests tests/kerf/test_usb_midi_io.cpp)
        target_link_libraries(kerf_usb_io_tests PRIVATE kerf_shared voltaseq_test_main)
        target_include_directories(kerf_usb_io_tests PRIVATE tests/kerf)
        add_test(NAME kerf_usb_io COMMAND kerf_usb_io_tests)
    endif()
endif()
