# What the programs and Switch2Sessions share.
add_library(Switch2Common STATIC
    console.cpp
    console.h
    fine_timer.cpp
    fine_timer.h
    selection.cpp
    selection.h)
target_include_directories(Switch2Common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Switch2Common PUBLIC Switch2Bluetooth PRIVATE winmm)
switch2_configure_target(Switch2Common)
