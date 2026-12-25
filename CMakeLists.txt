cmake_minimum_required(VERSION 3.28)
project(Switch2Windows VERSION 0.1.0 LANGUAGES CXX)

option(SWITCH2_BUILD_TESTS "Build the unit tests" ON)
option(SWITCH2_ENABLE_ASAN "Build with AddressSanitizer" OFF)
option(SWITCH2_ENABLE_ANALYZE "Run MSVC static analysis (/analyze)" OFF)
set(SWITCH2_CLANG_TIDY "" CACHE FILEPATH "Path to clang-tidy; empty disables it")

if(NOT MSVC OR MSVC_VERSION LESS 1952)
    message(FATAL_ERROR "Switch2Windows needs MSVC 14.52 or later (Visual Studio 2026).")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# These apply to dependencies as well, because they must match across the whole program.
add_compile_definitions(_MSVC_STL_HARDENING=1)
if(SWITCH2_ENABLE_ASAN)
    add_compile_options(/fsanitize=address)
    add_link_options(/INCREMENTAL:NO)
endif()

include(cmake/ProjectOptions.cmake)

add_subdirectory(src/Switch2Protocol)
add_subdirectory(src/Switch2Bluetooth)
add_subdirectory(tools/Switch2BluetoothDiagnostic)

if(SWITCH2_BUILD_TESTS)
    enable_testing()
    include(cmake/GoogleTest.cmake)
    add_subdirectory(tests)
endif()
