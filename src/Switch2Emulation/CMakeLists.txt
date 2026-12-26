# Hardware-independent: a virtual Pro Controller 2 and the USB/IP protocol, without any networking.
add_library(Switch2Emulation STATIC
    include/switch2/emulation/command_responder.h
    include/switch2/emulation/descriptors.h
    include/switch2/emulation/motion_packet.h
    include/switch2/emulation/pro_input_report.h
    include/switch2/emulation/stick_scaling.h
    include/switch2/emulation/usbip_session.h
    include/switch2/emulation/virtual_controller.h
    src/byte_writer.h
    src/command_responder.cpp
    src/descriptors.cpp
    src/motion_packet.cpp
    src/pro_input_report.cpp
    src/stick_scaling.cpp
    src/usbip_session.cpp
    src/virtual_controller.cpp)
target_include_directories(Switch2Emulation PUBLIC include)
target_link_libraries(Switch2Emulation PUBLIC Switch2ControllerCore)
switch2_configure_target(Switch2Emulation)
