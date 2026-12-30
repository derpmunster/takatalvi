cmake_minimum_required(VERSION 3.24)

# The product name lives here and nowhere else (D10). FX, windows, bundles and file names follow it.
set(TKT_PRODUCT_NAME "Takatalvi" CACHE STRING "Product name")
set(TKT_COMPANY_NAME "Takatalvi" CACHE STRING "Vendor name shown by hosts")

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS (D3)")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

project(takatalvi VERSION 0.1.0 LANGUAGES C CXX)

option(TKT_BUILD_PLUGINS "Build the plugins (needs JUCE)" ON)
# FL Studio runs on Windows and macOS. On Linux the native plugins are only good for the tests.
if(WIN32 OR APPLE)
    set(tkt_fl_default ON)
else()
    set(tkt_fl_default OFF)
endif()
option(TKT_BUILD_FL "Build the native FL Studio plugins too (fetches Image-Line's SDK)" ${tkt_fl_default})
option(TKT_BUILD_TOOLS "Build the offline renderer" ON)
option(TKT_BUILD_TESTS "Build the tests" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Warnings and floating-point rules for our own code. No fast-math and no fused multiply-add
# chosen by the compiler, so that a build gives the same bits every time.
add_library(tkt_flags INTERFACE)
if(MSVC)
    target_compile_options(tkt_flags INTERFACE /W4 /fp:precise /utf-8)
else()
    target_compile_options(tkt_flags INTERFACE -Wall -Wextra -ffp-contract=off)
endif()

add_subdirectory(core)

if(TKT_BUILD_TOOLS OR TKT_BUILD_TESTS)
    add_subdirectory(tools)
endif()

if(TKT_BUILD_TESTS)
    enable_testing()
endif()

if(TKT_BUILD_PLUGINS)
    include(FetchContent)
    # JUCE 9.0.7 (D12), pinned by commit. To use a clone you already have:
    #   -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
    set(TKT_JUCE_COMMIT ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG ${TKT_JUCE_COMMIT})
    FetchContent_MakeAvailable(juce)

    # An override that is not the pinned commit would quietly give a different product.
    if(FETCHCONTENT_SOURCE_DIR_JUCE)
        execute_process(COMMAND git -C "${FETCHCONTENT_SOURCE_DIR_JUCE}" rev-parse HEAD
            OUTPUT_VARIABLE tkt_juce_head OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(NOT tkt_juce_head STREQUAL TKT_JUCE_COMMIT)
            message(FATAL_ERROR "The JUCE clone is at '${tkt_juce_head}', but ${TKT_JUCE_COMMIT} is pinned.")
        endif()
    endif()

    if(TKT_BUILD_FL)
        include(cmake/FLStudioSDK.cmake)
    endif()
    add_subdirectory(ui)
    add_subdirectory(plugins)
endif()

if(TKT_BUILD_TESTS)
    add_subdirectory(tests)
endif()
