# 4.5 is the oldest version checked to use /std:c++23 rather than /std:c++latest.
cmake_minimum_required(VERSION 4.5)
project(ProCon2SteamBridge VERSION 0.1.0 LANGUAGES CXX RC)

option(SWITCH2_BUILD_TESTS "Build the unit tests" ON)
option(SWITCH2_ENABLE_ASAN "Build with AddressSanitizer" OFF)
option(SWITCH2_ENABLE_ANALYZE "Run MSVC static analysis (/analyze)" OFF)
option(SWITCH2_BUILD_FUZZERS "Build the fuzzers instead of the tools and tests" OFF)
set(SWITCH2_CLANG_TIDY "" CACHE FILEPATH "Path to clang-tidy; empty disables it")

if(NOT MSVC OR MSVC_VERSION LESS 1952)
    message(FATAL_ERROR "ProCon2 Steam Bridge needs MSVC 14.52 or later (Visual Studio 2026).")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "ProCon2 Steam Bridge supports only x64. Use an x64 build environment.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Put the Visual C++ runtime into the programs, so that people do not have to install it.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# These apply to dependencies as well, because they must match across the whole program.
add_compile_definitions(_MSVC_STL_HARDENING=1)
set(compilesCode "$<COMPILE_LANGUAGE:C,CXX>") # Not the resource file of the tray program.
add_compile_options("$<${compilesCode}:/guard:cf;/guard:ehcont>")
add_link_options(/guard:cf /guard:ehcont /CETCOMPAT /INCREMENTAL:NO)
# Keep the folders of the PC that builds it out of the programs: source paths and the debug file.
file(TO_NATIVE_PATH "${PROJECT_SOURCE_DIR}" sourceFolder)
add_compile_options("$<${compilesCode}:/d1trimfile:${sourceFolder}>")
add_link_options(/PDBALTPATH:%_PDB%)
if(SWITCH2_ENABLE_ASAN)
    add_compile_options("$<${compilesCode}:/fsanitize=address>")
endif()
if(SWITCH2_BUILD_FUZZERS)
    # Measures which code each input reaches. It also brings its own main function, which is why the
    # tools and tests are left out.
    add_compile_options(/fsanitize=fuzzer)
    # The library's own checks normally end the program at once, before the fuzzer can save the input.
    add_compile_definitions(_MSVC_STL_USE_ABORT_AS_DOOM_FUNCTION)
endif()

include(cmake/ProjectOptions.cmake)

add_subdirectory(src/Protocol)
add_subdirectory(src/Bluetooth)
add_subdirectory(src/ControllerCore)
add_subdirectory(src/Emulation)
add_subdirectory(src/Common)
if(NOT SWITCH2_BUILD_FUZZERS)
    include(cmake/Opus.cmake)
    add_subdirectory(src/Audio)
endif()
add_subdirectory(src/Sessions) # With fuzzers, only the part they test.
add_subdirectory(fuzz)

if(SWITCH2_BUILD_FUZZERS)
    return()
endif()

# One short folder for every program, so that moving their code does not move them.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
add_subdirectory(src/Tray)
add_subdirectory(tools/BluetoothDiagnostic)
add_subdirectory(tools/VirtualController)
unset(CMAKE_RUNTIME_OUTPUT_DIRECTORY) # The tests stay with their own files.

if(SWITCH2_BUILD_TESTS)
    enable_testing()
    include(cmake/GoogleTest.cmake)
    add_subdirectory(tests)
endif()
