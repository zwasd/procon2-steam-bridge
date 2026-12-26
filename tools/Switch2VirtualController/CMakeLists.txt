# Everything that can be tested without a controller or a USB/IP driver.
add_library(Switch2VirtualControllerSupport STATIC
    attach_schedule.cpp
    attach_schedule.h
    controller_link.h
    controller_list.cpp
    controller_list.h
    host_requests.cpp
    host_requests.h
    server_options.cpp
    server_options.h
    session_input.cpp
    session_input.h
    usbip_client.cpp
    usbip_client.h)
target_include_directories(Switch2VirtualControllerSupport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Switch2VirtualControllerSupport
    PUBLIC Switch2ControllerCore Switch2Emulation Switch2ToolSupport
    PRIVATE ole32 shell32)
switch2_configure_target(Switch2VirtualControllerSupport)

add_executable(Switch2VirtualController
    controller_input.cpp
    controller_input.h
    main.cpp
    menu.cpp
    menu.h
    network.cpp
    network.h
    server.cpp
    server.h)
target_link_libraries(Switch2VirtualController PRIVATE
    Switch2VirtualControllerSupport windowsapp winmm ws2_32)
switch2_configure_target(Switch2VirtualController)
