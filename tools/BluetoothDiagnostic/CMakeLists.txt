# Everything that can be tested without a controller.
add_library(Switch2DiagnosticSupport STATIC
    capture.cpp
    capture.h
    options.cpp
    options.h
    report_statistics.cpp
    report_statistics.h
    sound_file.cpp
    sound_file.h)
target_include_directories(Switch2DiagnosticSupport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Switch2DiagnosticSupport PUBLIC Switch2Common)
switch2_configure_target(Switch2DiagnosticSupport)

add_executable(Switch2BluetoothDiagnostic
    battery_command.cpp
    capture_command.cpp
    commands.h
    find_controller.cpp
    find_controller.h
    input_watch.cpp
    input_watch.h
    inspect_command.cpp
    main.cpp
    pair_command.cpp
    rumble_command.cpp
    sound_command.cpp)
target_link_libraries(Switch2BluetoothDiagnostic PRIVATE
    Switch2ControllerCore Switch2DiagnosticSupport windowsapp)
switch2_configure_target(Switch2BluetoothDiagnostic)
