# What the command-line tools share.
add_library(Switch2ToolSupport STATIC
    console.cpp
    console.h
    selection.cpp
    selection.h)
target_include_directories(Switch2ToolSupport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Switch2ToolSupport PUBLIC Switch2Bluetooth)
switch2_configure_target(Switch2ToolSupport)
