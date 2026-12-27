# Everything that can be tested without a USB/IP client.
add_library(Switch2VirtualControllerSupport STATIC
    demo_input.cpp
    demo_input.h
    server_options.cpp
    server_options.h)
target_include_directories(Switch2VirtualControllerSupport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Switch2VirtualControllerSupport PUBLIC Switch2SessionSupport)
switch2_configure_target(Switch2VirtualControllerSupport)

add_executable(Switch2VirtualController main.cpp)
target_link_libraries(Switch2VirtualController PRIVATE
    Switch2Sessions Switch2VirtualControllerSupport)
switch2_configure_target(Switch2VirtualController)
