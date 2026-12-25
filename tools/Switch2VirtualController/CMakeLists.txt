# Everything that can be tested without a controller or a USB/IP driver.
add_library(Switch2VirtualControllerSupport STATIC usbip_client.cpp usbip_client.h)
target_include_directories(Switch2VirtualControllerSupport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Switch2VirtualControllerSupport PRIVATE ole32 shell32)
switch2_configure_target(Switch2VirtualControllerSupport)

add_executable(Switch2VirtualController controller_input.cpp controller_input.h main.cpp)
target_link_libraries(Switch2VirtualController PRIVATE
    Switch2ControllerCore Switch2DiagnosticSupport Switch2Emulation Switch2VirtualControllerSupport
    windowsapp winmm ws2_32)
switch2_configure_target(Switch2VirtualController)
