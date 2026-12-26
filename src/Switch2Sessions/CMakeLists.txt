# Everything that can be tested without a controller or a USB/IP driver.
add_library(Switch2SessionSupport STATIC
    include/switch2/sessions/attach_schedule.h
    include/switch2/sessions/battery_warning.h
    include/switch2/sessions/controller_link.h
    include/switch2/sessions/controller_list.h
    include/switch2/sessions/controller_manager.h
    include/switch2/sessions/host_requests.h
    include/switch2/sessions/report_schedule.h
    include/switch2/sessions/saved_controllers.h
    include/switch2/sessions/saved_volume.h
    include/switch2/sessions/session_settings.h
    include/switch2/sessions/session_input.h
    include/switch2/sessions/session_status.h
    include/switch2/sessions/usbip_client.h
    include/switch2/sessions/wake_event.h
    include/switch2/sessions/wanted_controllers.h
    src/attach_schedule.cpp
    src/battery_warning.cpp
    src/controller_list.cpp
    src/host_requests.cpp
    src/known_folder.cpp
    src/known_folder.h
    src/report_schedule.cpp
    src/saved_controllers.cpp
    src/saved_file.cpp
    src/saved_file.h
    src/saved_volume.cpp
    src/session_input.cpp
    src/session_status.cpp
    src/usbip_client.cpp
    src/wake_event.cpp
    src/wanted_controllers.cpp)
target_include_directories(Switch2SessionSupport PUBLIC include)
target_link_libraries(Switch2SessionSupport
    PUBLIC Switch2Common Switch2ControllerCore Switch2Emulation
    PRIVATE ole32 shell32)
switch2_configure_target(Switch2SessionSupport)

if(SWITCH2_BUILD_FUZZERS)
    return()
endif()

# What the command line program and the tray icon share.
add_library(Switch2Sessions STATIC
    include/switch2/sessions/controller_input.h
    include/switch2/sessions/network.h
    include/switch2/sessions/server.h
    src/controller_input.cpp
    src/controller_manager.cpp
    src/controller_session.cpp
    src/controller_session.h
    src/network.cpp
    src/server.cpp
    src/sound_player.cpp
    src/sound_player.h)
target_link_libraries(Switch2Sessions PUBLIC
    Switch2Audio Switch2SessionSupport windowsapp ws2_32)
switch2_configure_target(Switch2Sessions)
