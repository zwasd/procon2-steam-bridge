# Everything that can be tested without a controller or a USB/IP driver.
add_library(Switch2VirtualControllerSupport STATIC
    attach_schedule.cpp
    attach_schedule.h
    battery_warning.cpp
    battery_warning.h
    controller_link.h
    controller_list.cpp
    controller_list.h
    host_requests.cpp
    host_requests.h
    report_schedule.cpp
    report_schedule.h
    saved_controllers.cpp
    saved_controllers.h
    saved_file.cpp
    saved_file.h
    saved_volume.cpp
    saved_volume.h
    server_options.cpp
    server_options.h
    session_input.cpp
    session_input.h
    session_status.cpp
    session_status.h
    usbip_client.cpp
    usbip_client.h
    wake_event.cpp
    wake_event.h
    wanted_controllers.cpp
    wanted_controllers.h)
target_include_directories(Switch2VirtualControllerSupport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Switch2VirtualControllerSupport
    PUBLIC Switch2ControllerCore Switch2Emulation Switch2ToolSupport
    PRIVATE ole32 shell32)
switch2_configure_target(Switch2VirtualControllerSupport)

if(SWITCH2_BUILD_FUZZERS)
    return()
endif()

add_executable(Switch2VirtualController
    controller_input.cpp
    controller_input.h
    controller_session.cpp
    controller_session.h
    main.cpp
    menu.cpp
    menu.h
    network.cpp
    network.h
    notification.cpp
    notification.h
    server.cpp
    server.h
    sound_player.cpp
    sound_player.h)
target_link_libraries(Switch2VirtualController PRIVATE
    Switch2Audio Switch2VirtualControllerSupport shell32 user32 windowsapp ws2_32)
switch2_configure_target(Switch2VirtualController)
