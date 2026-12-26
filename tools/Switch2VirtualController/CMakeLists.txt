# Everything that can be tested without a controller or a USB/IP driver.
add_library(Switch2VirtualControllerSupport STATIC
    attach_schedule.cpp
    attach_schedule.h
    battery_warning.cpp
    battery_warning.h
    controller_link.h
    controller_list.cpp
    controller_list.h
    controller_manager.h
    host_requests.cpp
    host_requests.h
    panel_layout.cpp
    panel_layout.h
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
    startup.cpp
    startup.h
    tray_menu.cpp
    tray_menu.h
    tray_picture.cpp
    tray_picture.h
    usbip_client.cpp
    usbip_client.h
    wake_event.cpp
    wake_event.h
    wanted_controllers.cpp
    wanted_controllers.h)
target_include_directories(Switch2VirtualControllerSupport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Switch2VirtualControllerSupport
    PUBLIC Switch2ControllerCore Switch2Emulation Switch2ToolSupport
    PRIVATE advapi32 ole32 shell32)
switch2_configure_target(Switch2VirtualControllerSupport)

if(SWITCH2_BUILD_FUZZERS)
    return()
endif()

# What the text menu and the tray icon share.
add_library(Switch2ControllerSessions STATIC
    controller_input.cpp
    controller_input.h
    controller_manager.cpp
    controller_session.cpp
    controller_session.h
    network.cpp
    network.h
    notification.cpp
    notification.h
    server.cpp
    server.h
    single_instance.cpp
    single_instance.h
    sound_player.cpp
    sound_player.h)
target_link_libraries(Switch2ControllerSessions PUBLIC
    Switch2Audio Switch2VirtualControllerSupport shell32 user32 windowsapp ws2_32)
switch2_configure_target(Switch2ControllerSessions)

add_executable(Switch2VirtualController
    main.cpp
    menu.cpp
    menu.h)
target_link_libraries(Switch2VirtualController PRIVATE Switch2ControllerSessions)
switch2_configure_target(Switch2VirtualController)

# Without a console window.
add_executable(Switch2Tray WIN32
    tray.cpp
    tray.h
    tray_main.cpp
    tray_panel.cpp
    tray_panel.h)
target_link_libraries(Switch2Tray PRIVATE Switch2ControllerSessions advapi32 comctl32 d2d1 dwmapi dwrite gdi32)
switch2_configure_target(Switch2Tray)
