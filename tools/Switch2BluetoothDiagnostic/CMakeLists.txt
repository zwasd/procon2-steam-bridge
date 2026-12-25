# Everything that can be tested without a controller.
add_library(Switch2DiagnosticSupport STATIC
    capture.cpp
    capture.h
    options.cpp
    options.h
    report_statistics.cpp
    report_statistics.h
    selection.cpp
    selection.h)
target_include_directories(Switch2DiagnosticSupport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Switch2DiagnosticSupport PUBLIC Switch2Bluetooth)
switch2_configure_target(Switch2DiagnosticSupport)

add_executable(Switch2BluetoothDiagnostic main.cpp)
target_link_libraries(Switch2BluetoothDiagnostic PRIVATE Switch2DiagnosticSupport windowsapp)
switch2_configure_target(Switch2BluetoothDiagnostic)
